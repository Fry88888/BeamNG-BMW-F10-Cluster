-- Opening state resolver for the CCE3 protocol, independent of the UDP sender.
local M = {}
local diagnostics = {}
local profilePath = "/settings/carcluster_openings.json"

local slots = {
  { id = "frontLeft", bit = 1, groups = {{"door_FL_coupler", "door_L_coupler", "doorFLCoupler", "doorFLLatchCoupler"}} },
  { id = "frontRight", bit = 2, groups = {{"door_FR_coupler", "door_R_coupler", "doorFRCoupler", "doorFRLatchCoupler"}} },
  { id = "rearLeft", bit = 4, groups = {{"door_RL_coupler", "doorRLCoupler", "doorRLLatchCoupler"}} },
  { id = "rearRight", bit = 8, groups = {{"door_RR_coupler", "doorRRCoupler", "doorRRLatchCoupler"}} },
  { id = "hood", bit = 16, groups = {
      {"hoodLatchCoupler", "hoodCoupler"},
      {"hoodLatchCouplerL", "hoodLCoupler", "hoodLatchL"},
      {"hoodLatchCouplerR", "hoodRCoupler", "hoodLatchR"},
    }, fallback = {"hoodCatchCoupler", "hood"} },
  { id = "trunk", bit = 32, groups = {
      {"trunkCoupler"}, {"tailgateLatchCoupler", "tailgateCoupler"},
      {"trunkCouplerL", "tailgateCouplerL", "barndoor_L_coupler"},
      {"trunkCouplerR", "tailgateCouplerR", "barndoor_R_coupler"},
      {"rearDoorCoupler", "hatchCoupler"},
    }, fallback = {"tailgateCatchCoupler", "trunk"} },
}

local byId = {}
local knownOwner = {}
for _, slot in ipairs(slots) do
  byId[slot.id] = slot
  for _, aliases in ipairs(slot.groups) do
    for _, name in ipairs(aliases) do knownOwner[name .. "_notAttached"] = slot.id end
  end
  for _, name in ipairs(slot.fallback or {}) do knownOwner[name .. "_notAttached"] = slot.id end
end

local positions = {
  frontLeft = {"frontleft", "leftfront", "fl", "lf"},
  frontRight = {"frontright", "rightfront", "fr", "rf"},
  rearLeft = {"rearleft", "leftrear", "backleft", "leftback", "rl", "lr"},
  rearRight = {"rearright", "rightrear", "backright", "rightback", "rr"},
}
local fuzzyNames = {
  hood = {"hood", "bonnet", "enginecover", "frunk", "frunklid", "hoodlid", "bonnetlid"},
  trunk = {"trunk", "trunklid", "boot", "bootlid", "liftgate", "tailgate", "rearhatch", "rearboot"},
}
local positiveSuffixes = {"notattached", "isopen", "opened", "open"}
local excluded = {"lock", "catch", "command", "request", "button", "input", "interact", "target",
                  "handle", "warning", "light", "damage", "broken", "removed", "cabinet", "cargo",
                  "sleeper", "trailer", "slider", "desired", "reboot"}
local context = {}
local profiles
local empty = {}
local guide

local function binary(value)
  if value == true or value == 1 then return true end
  if value == false or value == 0 then return false end
  return nil
end

local function endsWith(value, suffix)
  return value:sub(-#suffix) == suffix
end

local function fuzzySlot(key)
  if knownOwner[key] then return nil end
  local normalized = key:lower():gsub("[^%w]", "")
  for _, word in ipairs(excluded) do
    if normalized:find(word, 1, true) then return nil end
  end
  local stem
  for _, suffix in ipairs(positiveSuffixes) do
    if endsWith(normalized, suffix) then
      stem = normalized:sub(1, #normalized - #suffix)
      break
    end
  end
  if not stem then return nil end
  stem = stem:gsub("coupler", ""):gsub("latch", "")
  for side, names in pairs(positions) do
    for _, name in ipairs(names) do
      if endsWith(stem, name .. "door") or endsWith(stem, "door" .. name) then return side end
    end
  end
  for panel, names in pairs(fuzzyNames) do
    for _, name in ipairs(names) do
      if endsWith(stem, name) then return panel end
    end
  end
  return nil
end

local function vehicleProfile(vehicle, portable)
  if type(vehicle) ~= "table" then return nil end
  local data = type(vehicle.data) == "table" and vehicle.data or {}
  local config = type(vehicle.config) == "table" and vehicle.config or {}
  local directory = vehicle.vehicleDirectory or data.vehicleDirectory or config.vehicleDirectory or vehiclePath
  local model
  if type(directory) == "string" then
    model = directory:gsub("\\", "/"):gsub("/+$", ""):match("([^/]+)$")
  end
  model = model or data.model or config.model or config.mainPartName
  if type(model) ~= "string" or model == "" then return nil end

  local filename = config.partConfigFilename
  if type(filename) ~= "string" then filename = "" end
  if portable then filename = filename:match("[^/\\]+$") or "" end
  local parts = {}
  if type(config.parts) == "table" then
    for slot, part in pairs(config.parts) do
      if type(slot) == "string" and type(part) == "string" then parts[#parts + 1] = slot .. "=" .. part end
    end
  end
  table.sort(parts)
  return model .. "|" .. filename:gsub("\\", "/") .. "|" .. table.concat(parts, ";"), model
end

-- Leave local profile keys untouched. The wire fingerprint excludes parent directories.
function M.portableProfile(vehicle)
  return vehicleProfile(vehicle, true)
end

local function readProfiles()
  if type(jsonReadFile) ~= "function" then return nil, "BeamNG JSON reader unavailable" end
  if FS and FS.fileExists then
    local checked, exists = pcall(FS.fileExists, FS, profilePath)
    if checked and not exists then return { version = 1, vehicles = {} } end
  end
  local ok, result = pcall(jsonReadFile, profilePath)
  if ok and result == nil and not (FS and FS.fileExists) then return { version = 1, vehicles = {} } end
  if not ok or type(result) ~= "table" or result.version ~= 1 or type(result.vehicles) ~= "table" then
    return nil, "opening profile file is unreadable or uses an unsupported version"
  end
  return result
end

local function savedFor(profile)
  local vehicle = profile and profiles and profiles.vehicles[profile]
  return type(vehicle) == "table" and vehicle or empty
end

local function mappingFor(saved, id)
  local value = saved[id]
  if type(value) == "table" and type(value.key) == "string" and type(value.openWhen) == "boolean" then return value end
  return nil
end

local function refresh(e)
  context.candidates = {}
  for key, value in pairs(e) do
    if type(key) == "string" and binary(value) ~= nil then
      local id = fuzzySlot(key)
      if id then
        local candidates = context.candidates[id] or {}
        candidates[#candidates + 1] = key
        context.candidates[id] = candidates
      end
    end
  end
  for _, candidates in pairs(context.candidates) do table.sort(candidates) end
  context.untilRefresh = 30
end

local function update(e, vehicle, force)
  local config = type(vehicle) == "table" and vehicle.config or nil
  if not context.initialized or context.vehicle ~= vehicle or context.config ~= config then
    context.vehicle, context.config, context.initialized = vehicle, config, true
    context.profile, context.model = vehicleProfile(vehicle)
    profiles = context.profile and readProfiles() or nil
    context.untilRefresh = 0
  end
  if force or context.e ~= e or context.untilRefresh <= 0 then refresh(e) end
  context.e = e
  context.untilRefresh = context.untilRefresh - 1
end

local function reserved(saved, id, key)
  if not next(saved) then return false end
  for _, slot in ipairs(slots) do
    if slot.id ~= id then
      local other = mappingFor(saved, slot.id)
      if other and other.key == key then return true end
    end
  end
  return false
end

local function resolveKnown(e, slot, saved, details)
  local opened, known = false, false
  local sources = details and {}
  for _, aliases in ipairs(slot.groups) do
    for _, name in ipairs(aliases) do
      local key = name .. "_notAttached"
      local value = binary(e[key])
      if value ~= nil and not reserved(saved, slot.id, key) then
        opened = opened or value
        known = true
        if sources then sources[#sources + 1] = key end
        break
      end
    end
  end
  if known then return opened, sources end
  return nil
end

local function resolve(e, slot, saved, details)
  local manual = mappingFor(saved, slot.id)
  if manual then
    local value = binary(e[manual.key])
    if value ~= nil then return value == manual.openWhen, details and {manual.key}, "saved" end
  end
  local value, sources = resolveKnown(e, slot, saved, details)
  if value ~= nil then return value, sources, "exact" end

  local detected, detectedKey
  for _, key in ipairs(context.candidates[slot.id] or empty) do
    local state = binary(e[key])
    if state ~= nil and not reserved(saved, slot.id, key) then
      if detectedKey then
        return nil, context.candidates[slot.id], "ambiguous"
      end
      detected, detectedKey = state, key
    end
  end
  if detectedKey then return detected, details and {detectedKey}, "matched" end

  for _, name in ipairs(slot.fallback or {}) do
    local key = name .. "_notAttached"
    local fallback = binary(e[key])
    if fallback ~= nil and not reserved(saved, slot.id, key) then
      return fallback, details and {key}, "exact"
    end
  end
  return nil, nil, "unknown"
end

-- An in-place parts update can change the profile without replacing v.config.
function M.invalidate()
  context.initialized = false
end

function M.read(e, vehicle)
  update(e, vehicle, false)
  local saved = savedFor(context.profile)
  local mask, doorsKnown, hoodKnown, trunkKnown, known = 0, false, false, false, 0
  for _, slot in ipairs(slots) do
    local value = resolve(e, slot, saved)
    if value ~= nil then
      known = known + slot.bit
      if value then mask = mask + slot.bit end
      if slot.bit < 16 then doorsKnown = true
      elseif slot.id == "hood" then hoodKnown = true
      else trunkKnown = true end
    end
  end
  return mask, doorsKnown, hoodKnown, trunkKnown, known
end

local function say(message)
  log("I", "CarCluster.openings", message)
end

local function currentElectrics()
  local e = electrics and electrics.values
  if type(e) ~= "table" then say("No live vehicle electrics available."); return nil end
  update(e, v, true)
  return e
end

local function sameVehicle()
  return guide and guide.vehicle == v and guide.profile == context.profile
end

function diagnostics.help()
  say("cc.status() | cc.start('frontLeft'/'frontRight'/'rearLeft'/'rearRight'/'hood'/'trunk') while shut")
  say("Open and cc.sample(), shut and cc.sample(), repeat once. Then cc.save() or cc.save('exactKey').")
  say("cc.cancel() ends diagnosis without changes. cc.forget('frontLeft') removes that saved mapping.")
  say("cc.packet() shows the most recent CCE3 snapshot prepared by the sender.")
end

function diagnostics.status()
  local e = currentElectrics()
  if not e then return nil end
  local saved = savedFor(context.profile)
  local report = {}
  say("Vehicle: " .. (context.model or "unknown") .. " (see live CCE status on the ESP32 web console)")
  for _, slot in ipairs(slots) do
    local value, keys, method = resolve(e, slot, saved, true)
    local state = value == nil and "unknown" or value and "open" or "closed"
    report[slot.id] = { state = state, keys = keys or {}, method = method }
    say(slot.id .. ": " .. state .. " [" .. method .. "] " .. table.concat(keys or {}, ", "))
  end
  return report
end

function diagnostics.start(id)
  if not byId[id] then say("Unknown opening: " .. tostring(id)); return false end
  local e = currentElectrics()
  if not e then return false end
  local candidates = {}
  for key, raw in pairs(e) do
    local state = binary(raw)
    if type(key) == "string" and state ~= nil and not reserved(savedFor(context.profile), id, key)
        and (not knownOwner[key] or knownOwner[key] == id) then
      candidates[key] = state
    end
  end
  guide = { id = id, vehicle = v, profile = context.profile, candidates = candidates, samples = 0 }
  say(id .. ": closed baseline captured. Open only this panel, let it settle, then run cc.sample().")
  return true
end

function diagnostics.sample()
  local e = currentElectrics()
  if not e or not sameVehicle() then guide = nil; say("Start a diagnosis for this vehicle first."); return nil end
  if guide.samples >= 4 then say("Diagnosis complete. Save a candidate or cancel."); return nil end
  guide.samples = guide.samples + 1
  local expectedOpen = guide.samples % 2 == 1
  local matches = {}
  for key, baseline in pairs(guide.candidates) do
    local actual = binary(e[key])
    local expected = baseline
    if expectedOpen then expected = not baseline end
    if actual ~= expected then
      guide.candidates[key] = nil
    else
      matches[#matches + 1] = key
    end
  end
  table.sort(matches)
  if #matches == 0 then
    guide = nil
    say("No binary signal followed this movement. Start again with the panel fully shut, or inspect the vehicle mod.")
  elseif guide.samples == 4 then
    say("Confirmed candidates: " .. table.concat(matches, ", "))
    say(#matches == 1 and "Run cc.save() to store the mapping." or "Run cc.save('exactKey') after checking the meaning.")
  else
    say((expectedOpen and "Shut" or "Open") .. " the same panel, let it settle, then run cc.sample().")
  end
  return matches
end

local function changeSaved(id, mapping)
  if not context.profile then say("No stable vehicle identity; mapping was not written."); return false end
  if type(jsonWriteFile) ~= "function" then say("BeamNG JSON writer unavailable."); return false end
  local document, problem = readProfiles()
  if not document then say(problem); return false end
  local vehicles = document.vehicles
  if vehicles[context.profile] ~= nil and type(vehicles[context.profile]) ~= "table" then
    say("The saved profile has an invalid structure."); return false
  end
  local saved = vehicles[context.profile] or {}
  if mapping and reserved(saved, id, mapping.key) then
    say("That signal is already mapped to a different opening."); return false
  end
  saved[id] = mapping
  vehicles[context.profile] = next(saved) and saved or nil
  local ok, result = pcall(jsonWriteFile, profilePath, document, true, nil, true)
  if not ok or result == false then say("Writing the opening profile failed."); return false end
  local verified = readProfiles()
  if not verified then say("Opening profile readback failed."); return false end
  local stored = (verified.vehicles[context.profile] or {})[id]
  if (mapping and (type(stored) ~= "table" or stored.key ~= mapping.key or stored.openWhen ~= mapping.openWhen))
      or (not mapping and stored ~= nil) then
    say("Opening profile readback did not match."); return false
  end
  profiles = verified
  say(id .. (mapping and " saved as " .. mapping.key or " returned to automatic detection"))
  return true
end

function diagnostics.save(key)
  if not currentElectrics() or not sameVehicle() or guide.samples ~= 4 then
    say("Complete two open/shut cycles on the same vehicle before saving."); return false
  end
  if not key then
    local first = next(guide.candidates)
    if not first or next(guide.candidates, first) then say("Choose an exact candidate key."); return false end
    key = first
  end
  local baseline = guide.candidates[key]
  if baseline == nil then say("That signal did not follow both test cycles."); return false end
  if not changeSaved(guide.id, {key = key, openWhen = not baseline}) then return false end
  guide = nil
  return true
end

function diagnostics.forget(id)
  if not byId[id] then say("Unknown opening: " .. tostring(id)); return false end
  if not currentElectrics() then return false end
  return changeSaved(id, nil)
end

function diagnostics.cancel()
  guide = nil
  say("Diagnosis cancelled.")
end

M.diagnostics = diagnostics
return M

