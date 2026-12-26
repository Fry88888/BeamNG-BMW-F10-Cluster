-- Runs against the two actual modules loaded from the verified game ZIP.
return function(protocol)
  local cc = protocol.openings
  local ffi = require("ffi")
  ffi.cdef("typedef struct {" .. protocol.getStructDefinition() .. "} CarClusterOpeningFixture;")
  local packet = ffi.new("CarClusterOpeningFixture")
  local saved, writes, failWrite = nil, 0, false
  local function copy(value)
    if type(value) ~= "table" then return value end
    local result = {}
    for k, item in pairs(value) do result[k] = copy(item) end
    return result
  end
  FS = { fileExists = function(_, path)
    assert(path == "/settings/carcluster_openings.json")
    return saved ~= nil
  end }
  jsonReadFile = function(path)
    assert(path == "/settings/carcluster_openings.json")
    return copy(saved)
  end
  jsonWriteFile = function(path, value, pretty, _, atomic)
    assert(path == "/settings/carcluster_openings.json" and pretty and atomic)
    if failWrite then return false end
    saved = copy(value)
    writes = writes + 1
    return true
  end
  local function vehicle(name, config, parts, values)
    v = {vehicleDirectory = "/vehicles/" .. name .. "/",
         config = {partConfigFilename = config, parts = parts}}
    electrics = {values = values}
  end
  local function wire(mask, doors, hood, trunk)
    protocol.fillStruct(packet)
    assert(packet.openings == mask, "unexpected openings mask: " .. tonumber(packet.openings))
    assert(math.floor(packet.valid / 2) % 2 == doors)
    assert(math.floor(packet.valid / 512) % 2 == hood)
    assert(math.floor(packet.valid / 1024) % 2 == trunk)
  end

  vehicle("modcar", "a.pc", {body="coupe", doors="doorA"}, {
    modFrontLeftDoorIsOpen = true, Mod_Front_Right_Door_NotAttached = 1,
    rearLeftDoorOpenRequest = 1, rightRearDoorHandleOpen = 1,
    customBonnetOpened = true, rearHatchIsOpen = 1,
    rearRightCabinetDoorOpen = 1, otherTrailerTailgateOpen = 1,
  })
  wire(51, 1, 1, 1)
  local state = cc.status()
  assert(state.frontLeft.method == "matched" and state.frontLeft.keys[1] == "modFrontLeftDoorIsOpen")
  assert(state.rearLeft.method == "unknown" and state.rearRight.method == "unknown")
  assert(cc.packet().openings == 51)
  assert(writes == 0)

  electrics.values.alternateFrontLeftDoorOpen = false
  electrics.values.door_FR_coupler_notAttached = 0
  state = cc.status()
  assert(state.frontLeft.method == "ambiguous" and #state.frontLeft.keys == 2)
  assert(state.frontRight.method == "exact" and state.frontRight.state == "closed")
  wire(48, 1, 1, 1)

  -- New channels can appear after startup and the same values table can change in place.
  electrics.values.alternateFrontLeftDoorOpen = nil
  electrics.values.modFrontLeftDoorIsOpen = nil
  electrics.values.newRearRightDoorOpen = 1
  electrics.values.customBonnetOpened = nil
  electrics.values.rearHatchIsOpen = nil
  for _ = 1, 31 do protocol.fillStruct(packet) end
  wire(8, 1, 0, 0)

  -- Closed-high signals are not inferred automatically. Two cycles prove their polarity.
  electrics.values = {opq = true, temporary = 0, unrelated = 0, door_FL_coupler_notAttached = 0}
  assert(cc.start("frontLeft"))
  assert(not cc.save())
  electrics.values.opq = false
  electrics.values.temporary = 1
  electrics.values.unrelated = 1
  assert(#cc.sample() == 3)
  electrics.values.opq = true
  electrics.values.temporary = 0
  assert(#cc.sample() == 2)
  electrics.values.opq = false
  assert(#cc.sample() == 1)
  electrics.values.opq = true
  assert(#cc.sample() == 1)
  assert(not cc.save("unrelated"))
  assert(cc.save())
  assert(writes == 1)
  assert(cc.status().frontLeft.method == "saved")
  electrics.values.opq = false
  wire(1, 1, 0, 0)
  electrics.values.opq = nil
  wire(0, 1, 0, 0)

  -- Another configuration or body of the same model must not inherit the mapping.
  vehicle("modcar", "b.pc", {doors="doorA", body="coupe"}, {opq=false})
  wire(0, 0, 0, 0)
  vehicle("modcar", "a.pc", {body="sedan", doors="doorA"}, {opq=false})
  wire(0, 0, 0, 0)
  vehicle("modcar", "a.pc", {doors="doorA", body="coupe"}, {opq=false})
  wire(1, 1, 0, 0)

  assert(cc.start("rearLeft"))
  vehicle("other", "a.pc", {}, {opq=true})
  assert(cc.sample() == nil and not cc.save())
  assert(writes == 1)

  -- Matching two diagnostic signals requires an explicit key selection.
  vehicle("other", "a.pc", {}, {moveA=0, moveB=0})
  assert(cc.start("trunk"))
  for i = 1, 4 do
    electrics.values.moveA = i % 2
    electrics.values.moveB = i % 2
    assert(#cc.sample() == 2)
  end
  assert(not cc.save())
  failWrite = true
  assert(not cc.save("moveB"))
  assert(writes == 1)
  failWrite = false
  assert(cc.save("moveB"))
  assert(writes == 2)
  electrics.values.moveB = true
  wire(32, 0, 0, 1)

  -- Fresh Vehicle Lua VM reads the verified JSON without rediscovery or writes.
  package.loaded["carcluster_openings"] = nil
  local restarted = require("carcluster_openings")
  local mask = restarted.read(electrics.values, v)
  assert(mask == 32 and writes == 2)

  vehicle("modcar", "a.pc", {body="coupe", doors="doorA"}, {opq=false})
  assert(cc.forget("frontLeft"))
  assert(writes == 3)
  wire(0, 0, 0, 0)
  vehicle("other", "a.pc", {}, {moveB=true})
  wire(32, 0, 0, 1)
  assert(cc.start("hood"))
  cc.cancel()
  assert(not cc.save())
  assert(writes == 3)

  -- Use BeamNG Vehicle Lua's own vehiclePath when v.config has no model name.
  v = {config={partConfigFilename="unnamed.pc"}}
  vehiclePath = "/vehicles/pathOnly/"
  electrics = {values={anonymous=0}}
  assert(cc.start("hood"))
  for i = 1, 4 do
    electrics.values.anonymous = i % 2
    assert(#cc.sample() == 1)
  end
  assert(cc.save() and writes == 4)
  electrics.values.anonymous = 1
  wire(16, 0, 1, 0)

  saved = {version = 42, vehicles = {}}
  assert(not cc.forget("trunk"))
  assert(saved.version == 42 and writes == 4)
end

