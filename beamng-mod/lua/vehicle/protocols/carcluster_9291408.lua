-- CarCluster 9291408-01 extension telemetry, CCE3 (20 bytes) or self-contained CCE4 (40 bytes).
--
-- CCE1/CCE2 are still accepted by the firmware, so this file can be rolled back
-- by installing the previous mod build without reflashing the ESP32.
--
-- Byte layout (little-endian, see docs/CCE-protocol.md):
--   0 magic "CCE3" | 4 flags:u16 | 6 openings:u8 | 7 gear:u8
--   8 cruiseKmh:u16 | 10 gearNumber:u8 | 11 ignitionLevel:u8
--   12 engineRunning:u8 | 13 tyres:u8 | 14 valid:u16 | 16 damage:u8
--   17 outsideTempRaw:u8 | 18 seq:u16
--
-- Rules followed here:
--   * A field is only marked valid when the vehicle actually exposes the key.
--   * "Not reported" (0xFF / clear valid bit) is never the same as "false".
--   * The receiver drops stale sequence numbers until the stream times out.

local M = {}
local useCCE4 = false  -- selected at packaging time
local revision = useCCE4 and "CCE4" or "CCE3"

local seq = 0
local lastOpenings, lastValid
local lastDriveModeCode = 0
local resolverReady, resolver = pcall(require, "carcluster_openings")
if not resolverReady then
  log("E", "CarCluster.openings", "Opening resolver unavailable: " .. tostring(resolver))
  resolver = { read = function() return 0, false, false, false end, diagnostics = {} }
end

M.openings = resolver.diagnostics
function M.openings.packet()
  if not lastValid then
    log("I", "CarCluster.openings", "No CCE packet prepared for this vehicle yet.")
    return nil
  end
  log("I", "CarCluster.openings", string.format("Prepared " .. revision .. " seq=%d openings=0x%02X valid=0x%04X driveMode=%d",
      seq, lastOpenings, lastValid, lastDriveModeCode))
  return { seq = seq, openings = lastOpenings, valid = lastValid, driveMode = lastDriveModeCode }
end

function M.getAddress() return settings.getValue("protocols_outgauge_address") end
function M.getPort() return settings.getValue("protocols_outgauge_port") end
function M.getMaxUpdateRate() return 30 end
function M.isPhysicsStepUsed() return false end

function M.getStructDefinition()
  return [[
    char magic[4];
    uint16_t flags;
    uint8_t openings;
    uint8_t gear;
    uint16_t cruiseKmh;
    uint8_t gearNumber;
    uint8_t ignitionLevel;
    uint8_t engineRunning;
    uint8_t tyres;
    uint16_t valid;
    uint8_t damage;
    uint8_t outsideTempRaw;
    uint16_t seq;
  ]] .. (useCCE4 and [[
    uint32_t session;
    uint32_t profile;
    uint16_t redline;
    uint16_t flagsKnown;
    uint8_t powertrain;
    uint8_t transmission;
    uint8_t openingsKnown;
    uint8_t tyresKnown;
    uint8_t faultsKnown;
    uint8_t faults;
    uint8_t stabilityKnown;
    uint8_t stability;
  ]] or "")
end

-- valid bit positions, mirrored in BenchProtocol.h
local VALID_FLAGS = 1
local VALID_DOORS = 2
local VALID_GEAR = 4
local VALID_CRUISE = 8
local VALID_IGNITION = 16
local VALID_ENGINE = 32
local VALID_TYRES = 64
local VALID_DAMAGE = 128
local VALID_OUTSIDETEMP = 256
local VALID_HOOD = 512
local VALID_TRUNK = 1024

local function binary(value)
  if value == true or value == 1 then return 1 end
  if value == false or value == 0 then return 0 end
end

local function either(a, b)
  if a == 1 or b == 1 then return 1 end
  if a == 0 or b == 0 then return 0 end
end

local function optional(fn, ...)
  if type(fn) ~= "function" then return nil end
  local ok, result = pcall(fn, ...)
  if ok then return result end
  return nil
end

-- Returns the first key that exists, plus whether any of them existed at all.
local function firstDefined(e, names)
  for _, name in ipairs(names) do
    local value = e[name]
    if value ~= nil then return value, true end
  end
  return nil, false
end

local wheelBits = {FL = 1, FR = 2, RL = 4, RR = 8}

-- Drive mode is packed into `flags` bits 13..15 (see docs/CCE-protocol.md). The
-- codes are the ones 0x3A7 accepts: 1 traction, 2 comfort, 4 sport, 5 sport+,
-- 6 DSC off, 7 eco pro. 0 means "this vehicle does not report a mode", so the
-- firmware applies its session policy. 3 has no cluster rendering and
-- is never sent.
local driveModeWeight = 8192
local driveModeReader, lastModeKey, lastModeName

local function classifyDriveMode(label)
  local text = string.lower(tostring(label or ""))
  if text:find("sport", 1, true) then
    if text:find("+", 1, true) or text:find("plus", 1, true) then return 5 end
    return 4
  end
  if text:find("eco", 1, true) then return 7 end
  if text:find("comfort", 1, true) or text:find("normal", 1, true) or
     text:find("default", 1, true) then return 2 end
  if text:find("traction", 1, true) or text:find("snow", 1, true) or
     text:find("rain", 1, true) or text:find("winter", 1, true) then return 1 end
  -- Track, race, drift and off-road do not prove DSC has been disabled.
  return 0
end

local function driveModeCode()
  lastModeKey, lastModeName = nil, nil
  if driveModeReader == nil then
    local ok, found = pcall(function()
      if controller and controller.getControllerSafe then
        return controller.getControllerSafe("driveModes")
      end
    end)
    driveModeReader = (ok and found) or false
  end
  local modes = driveModeReader
  if not modes or type(modes.getCurrentDriveModeKey) ~= "function" then return 0 end
  -- Both helpers are declared without a self parameter, so they are called with
  -- a dot: a colon would shift the argument list and return nothing.
  local ok, key = pcall(function() return modes.getCurrentDriveModeKey() end)
  if not ok or key == nil then return 0 end
  local label = key
  if modes.getDriveModeData then
    local got, data = pcall(function() return modes.getDriveModeData(key) end)
    if got and data and data.name then label = data.name end
  end
  lastModeKey, lastModeName = key, label
  local code = classifyDriveMode(label)
  if code == 0 then code = classifyDriveMode(key) end
  return code
end

local function deflatedTyres()
  local byName, mask, known = {}, 0, 0
  for _, wheel in pairs(wheels and wheels.wheels or {}) do
    local name = wheel.name
    if wheelBits[name] then
      -- An ambiguous duplicate cannot be attributed to one corner safely.
      if byName[name] ~= nil then byName[name] = false
      else byName[name] = binary(wheel.isTireDeflated) or false end
    end
  end
  for name, value in pairs(byName) do
    if value then
      known = known + wheelBits[name]
      mask = mask + wheelBits[name] * value
    end
  end
  return mask, known
end

-- Small deterministic fingerprint. No path or part name is sent over UDP.
local function fingerprint(text)
  if not text then return 0 end
  local hash = 5381
  for i = 1, #text do hash = (hash * 33 + text:byte(i)) % 4294967296 end
  return hash ~= 0 and hash or 1
end

local session, profile, vehicle, config, seats, profileText, refresh
local generation = 0
local function reset()
  session, driveModeReader, lastOpenings, lastValid = nil, nil, nil, nil
end
M.init, M.reset = reset, reset

local function identify()
  local currentConfig = v and v.config
  local currentSeats = playerInfo and playerInfo.seatedPlayers
  local changed = not session or vehicle ~= v or config ~= currentConfig or seats ~= currentSeats
  if changed or refresh <= 0 then
    local text = resolver.portableProfile and resolver.portableProfile(v)
    if changed or profileText ~= text then
      generation = generation + 1
      local entropy = table.concat({tostring(objectId), tostring(optional(os and os.time)),
        tostring(optional(os and os.clock)), tostring({}), tostring(generation)}, ":")
      session, profile = fingerprint(entropy), fingerprint(text)
      vehicle, config, seats, profileText = v, currentConfig, currentSeats, text
      seq, driveModeReader = 0, nil
      if resolver.invalidate then resolver.invalidate() end
    end
    refresh = 30
  end
  refresh = refresh - 1
end

local transmissions = {automaticGearbox=1, dctGearbox=1, cvtGearbox=1,
                       manualGearbox=2, sequentialGearbox=2}
local function capabilities(e)
  local devices = optional(powertrain and powertrain.getDevices)
  local engine, fuel, gearbox, motor, thermal
  local multiple = false
  if type(devices) ~= "table" then return 0, 0, 0, false end
  for _, device in pairs(devices) do
    if device.type == "combustionEngine" then
      multiple = engine ~= nil
      engine = device
      fuel = ({gasoline=1, diesel=2})[device.requiredEnergyType]
      local configData = v and v.data and v.data[device.name]
      thermal = type(configData) == "table" and configData.thermalsEnabled == true
    elseif device.type == "electricMotor" then
      motor = true
    elseif transmissions[device.type] then
      local value = transmissions[device.type]
      if gearbox and gearbox ~= value then gearbox = 0 else gearbox = value end
    end
  end
  local kind = motor and (engine and 4 or 3) or (not multiple and fuel or 0)
  local limit = engine and (tonumber(engine.maxRPM) or tonumber(e.maxrpm))
  if multiple or not limit or not (limit >= 500 and limit <= 20000) then limit = 0 end
  return kind, gearbox or 0, math.floor(limit), thermal and not multiple
end

local function faultState(e, thermal)
  local hot = optional(damageTracker and damageTracker.getDamage, "engine", "coolantOverheating")
  -- damageTracker also returns false when the key is absent.
  if not thermal and hot ~= true then hot = nil end
  local damage = damageTracker and damageTracker.getDamage
  local oil, brake = binary(e.lowOilPressure), binary(e.brakeFault)
  for _, key in ipairs({"starvedOfOil", "oilLevelCritical", "oilOverheating"}) do
    local state = binary(optional(damage, "engine", key))
    if thermal or state == 1 then oil = either(oil, state) end
  end
  -- wheels.lua publishes a positive efficiency during heat fade, zero on
  -- recovery. Missing damage keys return false, not a measured zero.
  for _, wheel in pairs(wheels and wheels.wheels or {}) do
    if type(wheel.name) == "string" then
      local fade = optional(damage, "wheels", "brakeOverHeat" .. wheel.name)
      if type(fade) == "number" and fade >= 0 and fade <= 1 then
        brake = either(brake, fade > 0 and 1 or 0)
      end
      if optional(damage, "wheels", "brake" .. wheel.name) == true then brake = 1 end
    end
  end
  local inputs = {binary(e.checkengine), oil, binary(e.batteryFault),
    binary(hot), brake, binary(e.steeringFault), binary(e.escFault)}
  local mask, known = 0, 0
  for index = 1, 7 do
    local value = inputs[index]
    if value then
      known = known + 2 ^ (index - 1)
      mask = mask + value * 2 ^ (index - 1)
    end
  end
  return mask, known
end

local function disabledState(e)
  -- getControllerSafe reports every missing controller to the game log.
  local esc = optional(controller and controller.getController, "esc")
  local configData = optional(esc and esc.getCurrentConfigData)
  local enabled = type(configData) == "table" and binary(configData.escEnabled)
  if enabled then return 1 - enabled end
  local supervisors = optional(controller and controller.getControllersByType,
    "drivingDynamics/supervisors/yawControl")
  if type(supervisors) == "table" then
    for _, yaw in pairs(supervisors) do
      local cfg = optional(yaw.getConfig)
      local active = type(cfg) == "table" and binary(cfg.isEnabled)
      if active then return 1 - active end
    end
  end
  return binary(e.escDisabled)
end

local function readCruise(e)
  local state = optional(cruiseControl and cruiseControl.getConfiguration)
  if type(state) ~= "table" then state = {} end
  return binary(state.isEnabled) or binary(e.cruiseControlActive),
         tonumber(state.targetSpeed) or tonumber(e.cruiseControlTarget)
end

local sources = {"lowbeam", "fog", "rearFog", "checkengine", "signal_left_input", "signal_right_input",
                 "hazard", false, false, false, "autoHoldActive"}
local function readFlags(e, cruiseActive)
  local flags, known = 0, 0
  local function add(weight, value)
    if value then
      known = known + weight
      flags = flags + value * weight
    end
  end
  for i, key in ipairs(sources) do
    if key then add(2 ^ (i - 1), binary(e[key])) end
  end
  add(128, cruiseActive)
  add(256, either(binary(e.escActive), binary(e.isYCBrakeActive)))
  add(512, either(binary(e.tcsActive), binary(e.isTCBrakeActive)))
  if binary(e.signal_left_input) and binary(e.signal_right_input) then add(2048, 1) end
  add(4096, either(binary(e.absActive), either(binary(e.abs_active), binary(e.isABSBrakeActive))))
  lastDriveModeCode = driveModeCode()
  return flags + lastDriveModeCode * driveModeWeight, known
end

-- Console sampling only. No writes and no additional data on the wire.
function M.openings.inspect(stage)
  local e = electrics and electrics.values or {}
  local rows = {}
  local function record(name, value, unit)
    local row = string.format("%s | %s | %s | %s", name, type(value), unit, tostring(value))
    rows[#rows + 1] = row
    log("I", "CarCluster.signals", row)
  end
  record("stage", stage, revision)
  record("profile", profile, "id")
  record("session", session, "id")
  record("driveMode.key", lastModeKey, "key")
  record("driveMode.name", lastModeName, "name")
  for _, name in ipairs({"gear", "gearIndex", "ignitionLevel", "engineRunning", "lowbeam",
      "escActive", "isYCBrakeActive", "tcsActive", "isTCBrakeActive", "absActive", "escDisabled",
      "checkengine", "lowOilPressure", "batteryFault", "brakeFault", "steeringFault", "escFault",
      "cruiseControlActive"}) do record(name, e[name], "state") end
  record("maxrpm", e.maxrpm, "rpm")
  record("cruiseControlTarget", e.cruiseControlTarget, "m/s")
  record("engine.coolantOverheating", optional(damageTracker and damageTracker.getDamage,
         "engine", "coolantOverheating"), "state (false may mean absent)")
  for _, device in pairs(optional(powertrain and powertrain.getDevices) or {}) do
    record(tostring(device.name), device.type, "device")
    if device.type == "combustionEngine" then
      record("requiredEnergyType", device.requiredEnergyType, "fuel")
      record("maxRPM", device.maxRPM, "rpm")
    end
  end
  for _, wheel in pairs(wheels and wheels.wheels or {}) do
    record(tostring(wheel.name) .. ".isTireDeflated", wheel.isTireDeflated, "state")
  end
  local _, _, _, thermal = capabilities(e)
  local faults, known = faultState(e, thermal)
  record("faultsKnown", known, "mask")
  record("faults", faults, "mask")
  record("escDisabled (resolved)", disabledState(e), "state")
  local yawControllers = optional(controller and controller.getControllersByType,
                                  "drivingDynamics/supervisors/yawControl")
  if type(yawControllers) == "table" then
    for _, yaw in pairs(yawControllers) do
      local parameters = optional(yaw.getConfig)
      if type(parameters) == "table" then record("yawControl.isEnabled", parameters.isEnabled, "state") end
    end
  end
  record("drivingDynamics.systemStateDegraded", optional(damageTracker and damageTracker.getDamage,
         "drivingDynamics", "systemStateDegraded"), "state (false may mean absent)")
  return rows
end

local tempKeys = { "ambientTemperature", "outsideTemperature", "airTemperature" }

function M.fillStruct(packet)
  local e = electrics and electrics.values
  if not e then
    packet.magic[0] = 0
    lastOpenings, lastValid = nil, nil
    return
  end
  packet.magic[0], packet.magic[1], packet.magic[2], packet.magic[3] = 67, 67, 69, 51 -- CCE3
  local valid = 0

  if useCCE4 then
    identify()
    packet.magic[3] = 52
  end
  local cruiseActive, cruiseSpeed = readCruise(e)
  local flags, flagsKnown = readFlags(e, cruiseActive)
  packet.flags = flags
  if flagsKnown ~= 0 or lastDriveModeCode ~= 0 then valid = valid + VALID_FLAGS end

  local openings, doorsKnown, hoodKnown, trunkKnown, openingsKnown = resolver.read(e, v)
  if doorsKnown then valid = valid + VALID_DOORS end
  if hoodKnown then valid = valid + VALID_HOOD end
  if trunkKnown then valid = valid + VALID_TRUNK end
  packet.openings = openings

  local gear = tostring(e.gear or "")
  local letter = gear:sub(1, 1)
  local number = tonumber(gear:match("%d+")) or tonumber(e.gearIndex) or 0
  if gear:match("^%d+$") then
    letter = number == 0 and "N" or "M"
  elseif gear == "-1" then
    letter = "R"
  end
  local supportedGear = letter ~= "" and ("PRNDSM"):find(letter, 1, true)
    and (gear:match("^[DSM]%d*$") or gear:match("^[PRN]$") or gear:match("^%d+$") or gear == "-1")
  packet.gear = supportedGear and letter:byte() or 0
  local numbered = letter == "D" or letter == "S" or letter == "M"
  packet.gearNumber = supportedGear and numbered and number >= 1 and number <= 9
      and number == math.floor(number) and number or 0
  if supportedGear then valid = valid + VALID_GEAR end

  packet.cruiseKmh = 0
  if cruiseSpeed and cruiseSpeed >= 0 and cruiseSpeed * 3.6 <= 300 then
    packet.cruiseKmh = math.floor(cruiseSpeed * 3.6 + 0.5)
    valid = valid + VALID_CRUISE
  end

  local ignition = tonumber(e.ignitionLevel)
  if ignition and ignition >= 0 and ignition <= 3 and ignition == math.floor(ignition) then
    packet.ignitionLevel = math.floor(ignition)
    valid = valid + VALID_IGNITION
  else
    packet.ignitionLevel = 255
  end
  if not binary(e.engineRunning) then
    packet.engineRunning = 255
  else
    packet.engineRunning = binary(e.engineRunning)
    valid = valid + VALID_ENGINE
  end

  local tyres, tyresKnown = deflatedTyres()
  packet.tyres = tyres
  if tyresKnown == 15 then valid = valid + VALID_TYRES end

  packet.damage = 0  -- CCE3 reserved field stays unchanged.
  if useCCE4 then
    local kind, gearbox, redline, thermal = capabilities(e)
    packet.session, packet.profile = session, profile
    packet.redline, packet.flagsKnown = redline, flagsKnown
    packet.powertrain, packet.transmission = kind, gearbox
    packet.openingsKnown, packet.tyresKnown = openingsKnown or 0, tyresKnown
    packet.faults, packet.faultsKnown = faultState(e, thermal)
    local disabled = disabledState(e)
    packet.stabilityKnown, packet.stability = disabled and 1 or 0, disabled or 0
  end

  local temperature, temperaturePresent = firstDefined(e, tempKeys)
  temperature = tonumber(temperature)
  if temperaturePresent and temperature and temperature == temperature and math.abs(temperature) < math.huge then
    -- Some environment channels are in Kelvin; anything above 150 is converted
    -- once instead of being sent as a nonsense cabin temperature.
    local celsius = temperature
    if celsius > 150 then celsius = celsius - 273.15 end
    celsius = math.floor(math.max(-40, math.min(87, celsius + 0.5)))
    packet.outsideTempRaw = math.max(0, math.min(254, celsius * 2 + 80))
    valid = valid + VALID_OUTSIDETEMP
  else
    packet.outsideTempRaw = 255
  end

  packet.valid = valid
  seq = (seq + 1) % 65536
  packet.seq = seq
  lastOpenings, lastValid = openings, valid
end

return M
