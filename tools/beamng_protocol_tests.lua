-- Synthetic fixtures from docs/CCE-protocol.md. Run with both packaged LuaJIT modules.
return function(module, version)
  local ffi = require("ffi")
  ffi.cdef("typedef struct {" .. module.getStructDefinition() .. "} ProtocolFixture;")
  local p = ffi.new("ProtocolFixture")
  local size = version == 4 and 40 or 20
  assert(ffi.sizeof(p) == size)
  local function send()
    ffi.fill(p, size)
    module.fillStruct(p)
    assert(ffi.string(p.magic, 4) == "CCE" .. version)
    assert(p.damage == 0 and p.valid < 2048)
  end
  local function has(bit) return math.floor(p.valid / bit) % 2 == 1 end
  local mode, hot = "sport+", false
  local engine = {type="combustionEngine", name="mainEngine", maxRPM=6800, requiredEnergyType="gasoline"}
  local devices = {engine, {type="automaticGearbox"}}
  powertrain = {getDevices=function() return devices end}
  damageTracker = {getDamage=function(group, key)
    assert(group == "engine" and key == "coolantOverheating")
    return hot
  end}
  local modes = {getCurrentDriveModeKey=function() return mode end}
  controller = {getControllerSafe=function(name)
    if name == "driveModes" then return modes end
  end}
  v = {vehicleDirectory="/vehicles/bastion/", config={partConfigFilename="/local/base_v6_A.pc",
       parts={engine="bastion_engine_v6", transmission="bastion_transmission_8A"}},
       data={mainEngine={thermalsEnabled=true}}}
  local e = {gear="D4", ignitionLevel=2, engineRunning=true, lowbeam=1,
    door_FL_coupler_notAttached=0, door_FR_coupler_notAttached=1,
    hoodLatchCoupler_notAttached=true, escActive=true, escDisabled=false, checkengine=0}
  electrics = {values=e}
  wheels = {wheels={{name="FL", isTireDeflated=true}, {name="RR", isTireDeflated=false}}}
  playerInfo = {seatedPlayers={[0]=true}}
  module.init()
  send()
  local vector = ffi.string(p, size)
  assert(not has(8) and not has(64) and p.tyres == 1 and p.openings == 18)
  assert(math.floor(p.flags / 8192) == 5)
  assert(p.gearNumber == 4 and p.seq == 1)
  assert(#module.openings.inspect("normal") > 20)
  for _, case in ipairs({{"S4","S",4}, {"M3","M",3}, {"N","N",0}, {"R","R",0},
      {"D10","D",0}, {"M12","M",0}, {"M","M",0}, {"D","D",0}, {"7","M",7}, {"-1","R",0}}) do
    e.gear = case[1]
    send()
    assert(p.gear == string.byte(case[2]) and p.gearNumber == case[3])
  end
  e.gear, e.gearIndex = "D", 11
  send()
  assert(p.gearNumber == 0)
  for _, label in ipairs({"race", "track", "off-road", "drift", "off", "coffee"}) do
    mode = label
    send()
    assert(math.floor(p.flags / 8192) == 0)
  end
  e.cruiseControlActive = true
  send()
  assert(not has(8) and math.floor(p.flags / 128)%2 == 1)
  cruiseControl = {getConfiguration=function() return {isEnabled=false, targetSpeed=20} end}
  send()
  assert(has(8) and p.cruiseKmh == 72 and math.floor(p.flags / 128)%2 == 0)
  cruiseControl = {getConfiguration=function() error("missing") end}
  e.cruiseControlTarget, e.engineRunning, e.ignitionLevel = 0/0, "?", 1.2
  send()
  assert(not has(8) and not has(16) and not has(32))
  if version == 3 then return vector end
  assert(p.session ~= 0 and p.profile ~= 0 and p.powertrain == 1 and p.transmission == 1)
  assert(p.redline == 6800 and p.openingsKnown == 19 and p.tyresKnown == 9)
  assert(p.stabilityKnown == 1 and p.stability == 0)
  assert(p.faultsKnown == 9 and p.faults == 0)
  local savedDamage = damageTracker.getDamage
  local damage = {}
  damageTracker.getDamage = function(group, key) return damage[group .. key] or false end
  local yawEnabled = false
  controller.getControllersByType = function(kind)
    assert(kind == "drivingDynamics/supervisors/yawControl")
    return {{getConfig=function() return {isEnabled=yawEnabled} end}}
  end
  for _, key in ipairs({"starvedOfOil","oilLevelCritical","oilOverheating"}) do
    damage["engine"..key], damage.wheelsbrakeOverHeatRR = true, 0.63
    send()
    assert(p.faults == 18 and p.stability == 1 and p.stabilityKnown == 1)
    damage["engine"..key], damage.wheelsbrakeOverHeatRR = false, 0
    yawEnabled = true
    send()
    assert(p.faults == 0 and p.stability == 0 and p.faultsKnown == 27)
    yawEnabled = false
  end
  damageTracker.getDamage, controller.getControllersByType = savedDamage, nil
  local escEnabled = false
  controller.getController = function(name)
    assert(name == "esc")
    return {getCurrentConfigData=function() return {escEnabled=escEnabled} end}
  end
  send()
  assert(p.stabilityKnown == 1 and p.stability == 1)
  escEnabled = true
  send()
  assert(p.stabilityKnown == 1 and p.stability == 0)
  controller.getController = nil
  e.engineRunning, e.oil, e.brake, e.absActive, e.escDisabled = 0, 1, 1, true, true
  send()
  assert(p.faults == 0 and p.stability == 1)
  e.checkengine, hot = 1, true
  send()
  assert(p.faults == 9)
  hot = false
  send()
  assert(p.faults == 1)
  e.checkengine = 0
  send()
  assert(p.faults == 0)
  e.lowOilPressure, e.batteryFault = true, true
  e.brakeFault, e.steeringFault, e.escFault = 1, true, 1
  send()
  assert(p.faults == 118 and p.faultsKnown == 127)
  e.batteryFault = 2
  send()
  assert(p.faults == 114 and p.faultsKnown == 123)
  local session, profile = p.session, p.profile
  module.reset()
  send()
  assert(p.profile == profile and p.session ~= session and p.seq == 1)
  session = p.session
  playerInfo.seatedPlayers = {[0]=true}
  send()
  assert(p.session ~= session and p.seq == 1)
  v.config = {partConfigFilename="D:/different/base_v6_A.pc",
              parts={transmission="bastion_transmission_8A", engine="bastion_engine_v6"}}
  send()
  assert(p.profile == profile)
  v.config.parts.engine = "bastion_engine_v8_large"
  for _ = 1, 31 do send() end
  assert(p.profile ~= profile)

  devices[2].type = "manualGearbox"
  engine.requiredEnergyType, engine.maxRPM = "diesel", 4600
  v = {vehicleDirectory="/vehicles/vivace/", config={partConfigFilename="ardente_190d_M.pc"}}
  electrics.values = {door_L_coupler_notAttached=0, door_R_coupler_notAttached=1}
  wheels.wheels = {{name="FR", isTireDeflated=true}, {name="FR", isTireDeflated=false}}
  send()
  assert(p.powertrain == 2 and p.transmission == 2 and p.redline == 4600)
  assert(p.openings == 2 and p.openingsKnown == 3 and p.tyresKnown == 0 and p.tyres == 0)
  assert(p.stabilityKnown == 0 and p.faultsKnown == 0 and p.faults == 0)
  devices = {{type="electricMotor"}}
  send()
  assert(p.powertrain == 3 and p.transmission == 0 and p.redline == 0)
  devices[2] = engine
  send()
  assert(p.powertrain == 4)
  v, powertrain, controller, wheels = nil, nil, nil, nil
  electrics.values = {}
  send()
  assert(p.profile == 0 and p.powertrain == 0 and p.valid == 0 and p.flagsKnown == 0)
  return vector
end
