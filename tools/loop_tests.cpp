// Host doubles for the hardware and HTTP transport only.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>
using std::min;
using std::max;
using byte = uint8_t;
using String = std::string;
static unsigned long tick = 100;
unsigned esp_random() { return 3452; }
unsigned long millis() { return tick; }
long random(long n) { return std::rand() % n; }
int map(int x, int a, int b, int c, int d) { return (x-a)*(d-c)/(b-a)+c; }
template<typename T> T constrain(T x, T a, T b) { return std::clamp(x,a,b); }
using portMUX_TYPE = int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0, CAN_OK=0, CAN_FAIL=1, MCP_EFLG_TXBO=32;
void portENTER_CRITICAL(int*) {}
void portEXIT_CRITICAL(int*) {}
struct MCP_CAN {
  std::map<int, std::vector<byte>> last;
  std::map<int, int> deliveries;
  int reject = -1;
  int errorCountTX() { return 0; }
  int errorCountRX() { return 0; }
  int getError() { return 0; }
  int sendMsgBuf(int id,int,int length,byte *data) {
    if (id == reject) return CAN_FAIL;
    last[id].assign(data, data + length);
    deliveries[id]++;
    return CAN_OK;
  }
};
struct Preferences {
  inline static std::map<String,std::vector<byte>> records;
  inline static bool fail = false;
  bool begin(const char*,bool) { return true; }
  void end() {}
  bool getBool(const char*,bool x) { return x; }
  int putBool(const char*,bool) { return 1; }
  size_t getBytesLength(String key) { return records[key].size(); }
  size_t getBytes(String key,void* p,size_t n) {
    auto& v = records[key];
    if (v.empty() || v.size()>n) return 0;
    std::memcpy(p,v.data(),v.size());
    return v.size();
  }
  size_t putBytes(String key,const void* p,size_t n) {
    if (fail) return 0;
    auto bytes = static_cast<const byte*>(p);
    records[key].assign(bytes,bytes+n);
    return n;
  }
};
struct mg_str {
  const char *buf;
  size_t len;
  mg_str(const char *b=nullptr):buf(b),len(b?strlen(b):0) {}
};
mg_str mg_http_var(mg_str body,mg_str name) {
  std::string_view input(body.buf,body.len);
  while (!input.empty()) {
    auto end=input.find('&');
    auto pair=input.substr(0,end);
    if (pair.substr(0,pair.find('='))==name.buf) {
      mg_str value(pair.data()+name.len+1);
      value.len=pair.size()-name.len-1;
      return value;
    }
    if (end==input.npos) break;
    input.remove_prefix(end+1);
  }
  return {};
}
int mg_http_get_var(const mg_str* body,const char* name,char* out,size_t n) {
  auto v=mg_http_var(*body,name);
  if (!v.buf) return -4;
  if (v.len>=n) return -3;
  std::memcpy(out,v.buf,v.len);
  out[v.len]=0;
  return v.len;
}
struct mg_connection { int code; char payload[32768]; };
void mg_http_reply(mg_connection *c,int code,const char*,const char* fmt,...) {
  c->code=code;
  va_list ap;
  va_start(ap,fmt);
  vsnprintf(c->payload,sizeof(c->payload),fmt,ap);
  va_end(ap);
}
struct IPAddress {
  operator bool() const { return false; }
  String toString() const { return {}; }
};
struct Network { IPAddress localIP() {return {};} } WiFi;
struct Partition {const char* label = "ota_0";} slot;
const Partition* esp_ota_get_running_partition() {return &slot;}
void esp_app_get_elf_sha256(char* b,size_t) { b[0]=0; }
void esp_ota_mark_app_valid_cancel_rollback() {}
struct Esp {int getFreeHeap(){return 123456;}} ESP;
#include "Other/Loop.inc"
#include "Clusters/BMW_F/BMWFSeriesCluster.cpp"

// Text pipe transport for smoke_test.py. No host or board ports are opened.
int smoke() {
  GameState game(ClusterConfiguration{});
  MCP_CAN can;
  BMWFSeriesCluster cluster(can,false);
  benchBegin(game,can);
  unsigned long now;
  String endpoint, data;
  while (std::cin>>now>>endpoint>>data) {
    auto step=[&]() {
      auto out=benchUpdate(game);
      cluster.updateWithGame(out);
    };
    while (tick+10 < now) {
      tick+=10;
      step();
    }
    tick=now;
    const mg_str body(data.c_str());
    bool ok=true;
    if (endpoint=="udp") {
      std::vector<byte> bytes;
      for (size_t i=0;i<data.size();i+=2) bytes.push_back(std::stoi(data.substr(i,2),nullptr,16));
      benchReceiveOutGauge(bytes.data(),bytes.size());
    } else if (endpoint=="manual") ok=setManual(body);
    else if (endpoint=="settings") ok=saveSettings(body);
    else if (endpoint=="options") ok=saveOptions(body);
    else if (endpoint=="action") ok=runAction(body);
    else if (endpoint=="fuel-calibration") ok=setFuelCalibration(body);
    else if (endpoint=="lamp-config") ok=setLampConfig(body);
    else if (endpoint=="lamp-test") ok=startLampTest(body);
    else if (endpoint=="lamp") ok=setLamp(body);
    else if (endpoint=="music") ok=updateMusic(body);
    else assert(endpoint=="state" || endpoint=="status");
    step();
    if (endpoint=="status") {
      mg_connection connection{};
      replyStatus(&connection);
      std::cout<<connection.payload<<std::endl;
    } else if (endpoint=="state") {
      std::cout<<"{\"speed\":"<<game.speed<<",\"left_indicator\":"<<game.leftTurningIndicator<<"}"<<std::endl;
    } else std::cout<<(ok?"OK":"INVALID")<<std::endl;
  }
  return 0;
}

int main(int argc, char** argv) {
  if (argc==2 && String(argv[1])=="--smoke") return smoke();
  assert(argc==4);
  GameState game(ClusterConfiguration{});
  MCP_CAN can;
  BMWFSeriesCluster cluster(can,false);
  benchBegin(game,can);
  assert(settings.speedGain==99 && settings.rpmGain==96 && settings.rpmMax==7900);
  assert(settings.fuelFull==98 && fuelCalibration.full==1500 && rightFuelCalibration.full==1500);
  assert(settings.gaugePeriod==20 && settings.rpmEncoding==2);
  // Existing raw telemetry fixtures assume unity gain and legacy encoding.
  settings.speedGain=settings.rpmGain=settings.fuelFull=100;
  settings.rpmMax=8000;
  settings.gaugePeriod=40;
  settings.rpmEncoding=0;
  applyLimits(game);
  settings.shift=2500;
  settings.bootSequence=0;
  pendingWarnings=0;
  byte base[96]={0,0,0,0,'b','e','a','m'};
  float speed=20, rpm=2700;
  memcpy(base+12,&speed,4);
  memcpy(base+16,&rpm,4);
  byte cce3[20]={'C','C','E','3',0,128,0,'D',0,0,4,2,0,0,53,0,0,255,1,0};
  auto receive=[&] { benchReceiveOutGauge(base,sizeof base); };
  auto extra=[&] { benchReceiveOutGauge(cce3,sizeof cce3); };
  mg_connection conn{};
  JsonDocument status;
  auto frame=[&](unsigned long now) {
    tick=now;
    auto out=benchUpdate(game);
    cluster.updateWithGame(out);
    replyStatus(&conn);
    assert(!deserializeJson(status,conn.payload));
    assert(status["gear"].as<int>()==out.gear);
    assert(status["fuel"].as<int>()==out.fuelQuantity);
    return out;
  };
  receive();
  extra();
  auto out=frame(100);
  printf("Sport: driver %d, API %d. Engine off: driver %.0f, API %d, cue %d\n",
         can.last[0x3A7][4],status["driveMode"].as<int>(),fineRpm,status["rpm"].as<int>(),int(shiftCue));
  fflush(stdout);
  assert(out.driveMode==4 && status["driveMode"]==4 && can.last[0x3A7][4]==4);
  assert(fineRpm==0 && status["rpm"]==0 && !shiftCue);
  assert(can.last[0xF3][2]==0);
  assert(status["ignitionState"]=="coast" && status["speed"]==72);
  assert(!runAction("action=selftest") && !runAction("action=tree"));
  assert(setManual("speed=12&rpm=3000&fuel=40&oil=50&gear=15&driveMode=7"));
  assert(frame(150).driveMode==7 && status["owner"]=="manual");
  assert(runAction("action=stop") && !runAction("action=tree") && manualLocked);
  assert(runAction("action=live"));
  assert(frame(180).driveMode==4 && status["manualValues"]["driveMode"]==7);
  assert(can.deliveries[0x3A7]==3);
  frame(679);
  assert(can.deliveries[0x3A7]==3);
  frame(680);
  assert(can.deliveries[0x3A7]==4);
  cce3[5]=0;
  extra();  // duplicate does not renew age
  assert(frame(1099).driveMode==4);
  assert(frame(1100).driveMode==2 && !extraOnline && status["rpm"]==2700);
  assert(!setManual("mask=64&speed=45&rpm=2300&oil=81&fuel=39&gear=14&driveMode=7",true));
  assert(setManual("mask=32&speed=45&rpm=2300&oil=81&fuel=39&gear=14&driveMode=7",true));
  out=frame(1110);
  assert(!manualLocked && status["mixMask"]==32 && out.driveMode==7 && can.last[0x3A7][4]==7);
  assert(out.speed==72 && out.rpm==2700 && !out.suppressDistanceCounting);
  assert(setManual("mask=63&speed=45&rpm=2300&oil=81&fuel=39&gear=14&gearNumber=5&driveMode=7",true));
  out=frame(1120);
  assert(out.speed==45 && out.rpm==2300 && out.oilTemperature==81 && out.fuelQuantity==39);
  assert(out.gear==GearState_Auto_D && out.gearNumber==5 && out.suppressDistanceCounting);
  assert(setManual("mask=32&speed=45&rpm=2300&oil=81&fuel=39&gear=14&driveMode=7",true));
  out=frame(1130);
  assert(out.speed==72 && out.rpm==2700 && out.driveMode==7 && !out.suppressDistanceCounting);
  assert(frame(2100).speed==0 && !shiftCue);
  assert(frame(4600).backlightBrightness==0 && appliedMix==0 && mixMask==32);
  assert(runAction("action=live") && mixMask==0);
  benchManualOverride();
  game.driveMode=5;
  receive();
  assert(frame(4700).driveMode==5 && manualLocked && status["owner"]=="original");
  assert(frame(6800).driveMode==5 && manualLocked);
  assert(runAction("action=live"));
  frame(6810);
  printf("PASS: source ownership, manual recovery, 3A7 change/keepalive, 1/2/2.5 s fallback\n");

  assert(!setFuelCalibration("empty=0&half=4&full=3"));
  assert(!setFuelCalibration("empty=4&half=3&full=2&rightEmpty=0&rightHalf=0&rightFull=2&format=1"));
  assert(fuelCalibration.half==4500);
  assert(setFuelCalibration("empty=9400&half=4400&full=1040&rightEmpty=9380&rightHalf=4300&rightFull=1010&format=1"));
  const char* enabled="followLights=1&ignitionLink=1&autoShift=1&cruiseLink=0&legacyWarnings=0&faultMask=127";
  assert(!saveOptions("followLights=1"));
  assert(!saveOptions("followLights=1&ignitionLink=1&autoShift=1&cruiseLink=0&legacyWarnings=0&faultMask=128"));
  Preferences::fail=true;
  assert(!saveOptions(enabled) && options.autoShift==0);
  Preferences::fail=false;
  assert(saveOptions(enabled));
  options={};
  fuelCalibration=rightFuelCalibration={};
  benchBegin(game,can);
  assert(options.autoShift && options.followLights && rightFuelCalibration.full==1010);
  assert(fuelCalibration.half==4400);
  printf("PASS: options write failure, readback and monotonic independent fuel profiles\n");

  byte four[40]={'C','C','E','4',1,128,0,'D',0,0,4,2,1,0,53,0,0,255,0,0,
                 1,0,0,0,12,0,0,0,0x70,0x17,1,0,1,1,0,0,127,3,1,0};
  auto link=[&](unsigned long now) {
    tick=now;
    ++four[18];
    receive();
    benchReceiveOutGauge(four,sizeof four);
    return frame(now);
  };
  quietTurn=true;
  // A steady OutGauge DL_TC in Sport+ must not manufacture interventions.
  GameState escProbe(ClusterConfiguration{});
  ExtendedTelemetry extProbe{};
  extProbe.valid = cce::ValidFlags;
  for (auto kind : {cce::Kind::Cce3, cce::Kind::Cce4}) {
    extProbe.kind = kind;
    for (unsigned active : {0u, 256u, 512u}) {
      escProbe.offroadLight = true;
      extProbe.flags = (5u << 13) | active;
      applyExtended(escProbe, extProbe);
      assert(escProbe.offroadLight == (active != 0));
    }
  }
  base[44]=32;
  base[45]=3;  // do not infer real faults from stock battery and oil bits
  options.faultMask=0;
  out=link(7000);
  assert(status["session"]==1 && shiftTarget==5700 && !automaticWarnings);
  assert(status["turnRequest"]==1 && status["turnOutput"]==0);
  assert(out.gear==GearState_Auto_D && out.gearNumber==4);
  assert(setManual("mask=32&speed=45&rpm=2300&oil=81&fuel=39&gear=14&driveMode=7",true));
  out=link(7010);
  assert(out.driveMode==7 && status["driveModeSource"]=="manual" && out.gearNumber==4);
  four[7]='S'; four[10]=5;
  out=link(7020);
  assert(out.driveMode==7 && out.gear==GearState_Auto_S && out.gearNumber==5);
  assert(runAction("action=live"));
  four[10]=4;
  assert(link(7030).driveMode==4 && status["mixMask"]==0);
  printf("PASS: Eco Pro override survives live CCE4 gear changes and releases to Sport\n");
  options.faultMask=127;
  four[7]='S';
  out=link(7060);
  assert(out.gear==GearState_Auto_S && out.gearNumber==4 && can.last[0x3FD][1]>>4==4);
  assert(automaticWarnings==(warningMask(34)|warningMask(212)));
  four[7]='M'; four[10]=3;
  out=link(7120);
  assert(out.gear==GearState_Manual_3 && can.last[0x3FD][1]>>4==3);
  settings.gaugePeriod=20;
  four[10]=9;
  assert(link(7140).gear==GearState_Manual_9 && can.last[0x3FD][1]>>4==8 && can.last[0xF3][5]==12);
  four[7]='D';
  assert(link(7160).gearNumber==9 && can.last[0x3FD][1]>>4==8);
  four[7]='N'; four[10]=0;
  assert(link(7180).gear==GearState_Auto_N && can.last[0x3FD][1]>>4==0);
  four[7]='R';
  assert(link(7240).gear==GearState_Auto_R && shownGearNumber==0);
  four[7]='M'; four[37]=2;
  can.reject=0x5C0;
  assert(link(7300).gear==GearState_Blank && automaticWarnings==warningMask(212));
  assert((pendingWarnings & warningMask(34)) && (sentWarningStates & warningMask(34)));
  can.reject=-1;
  four[5]=0;
  assert(link(7360).driveMode==4 && status["driveModeSource"]=="held");
  assert(sentWarningStates==warningMask(212));
  four[37]=3;
  link(7420);
  assert(sentWarningStates==(warningMask(34)|warningMask(212)));
  assert(link(7600).backlightBrightness==64);
  base[44] |= 2;
  four[4] &= ~cce::FlagLowBeam;
  out=link(7900);
  assert(out.mainLights && out.highBeam && out.backlightBrightness==28);
  base[44] &= ~2;
  four[4] |= cce::FlagLowBeam;
  receive();
  assert(frame(8900).backlightBrightness==28 && !extraOnline);
  assert(frame(9500).backlightBrightness==100);
  for (byte id=2; id<=11; ++id) {
    four[20]=id; four[18]=0; four[37]=0;
    four[32]=3;
    out=link(9600+id*60);
    assert(out.driveMode==2 && status["session"]==id && !automaticWarnings && shiftTarget==2500);
  }
  four[20]=10; four[37]=7;
  link(10320);
  assert(status["session"]==11 && !automaticWarnings);
  four[20]=11;
  for (byte fault=1; fault<=64; fault*=2) {
    for (byte value : {fault,byte(0),fault,byte(0)}) {
      four[37]=value;
      link(tick+60);
      assert(bool(automaticWarnings)==bool(value));
    }
  }
  four[32]=1; four[12]=0;
  link(12060);
  assert(automaticWarnings & warningMask(213));
  four[32]=3;
  link(12070);
  assert(!(automaticWarnings & warningMask(213)));
  four[32]=1; four[12]=1; four[39]=1;
  link(12080);
  assert(automaticWarnings & warningMask(36));
  four[39]=0;
  link(12090);
  assert(!(automaticWarnings & warningMask(36)));
  four[11]=1;
  out=link(12100);
  assert(!out.ignition && status["speed"]==0 && status["brightness"]==0);
  speed=0; rpm=0; memcpy(base+12,&speed,4); memcpy(base+16,&rpm,4);
  four[12]=0;
  settings.bootSequence=1;
  link(12800);
  four[11]=2;
  link(12900);
  assert(mode==Mode::SelfTest && bootSequenceActive);
  four[12]=1;
  link(12960);
  assert(mode==Mode::Idle && bootSequenceDone);
  four[12]=0;
  link(13020);
  assert(mode==Mode::Idle);
  assert(runAction("action=selftest"));
  speed=1; memcpy(base+12,&speed,4);
  link(13080);
  assert(mode==Mode::Idle);
  printf("PASS: CCE4, seven faults/repair, lost clear retry, 10 reloads, gear, beam fade, ignition\n");

  auto request=[&](String body, int code) {
    serveShow(&conn,body.c_str());
    assert(conn.code==code);
  };
  request("action=start",409);
  frame(15100);
  assert(startLampTest("id=2"));
  request("action=start",409);
  assert(!runAction("action=tree"));
  assert(runAction("action=stop"));
  assert(setLamp("id=13&on=1"));
  request("action=start",200);
  const auto sid=std::to_string(show.id());
  const auto data="action=frame&session="+sid+"&seq=1&ms=200&speed=70&rpm=75&oil=40&fuel=30&light=90&group=4&accent=1";
  request(data,200);
  request(data,409);
  assert(frame(15200).suppressDistanceCounting && status["turnOutput"]==0);
  assert(automaticWarnings==warningMask(58) && !(sentWarningStates & warningMask(212)));
  frame(16700);
  assert(mode==Mode::Idle && !show.id() && requestedWarnings==warningMask(212));
  request(data,409);
  assert(runAction("action=live"));
  assert(runAction("action=tree"));
  four[12]=1;  // Resume with the engine running, no charge check.
  link(16800);
  assert(mode==Mode::Idle && !automaticWarnings && !requestedWarnings);
  frame(19000);
  request("action=start",200);
  link(19100);
  assert(mode==Mode::Idle && !show.id());
  printf("PASS: production show routes, late/duplicate frame, conflict, mute, game resume. Status %zu B\n", strlen(conn.payload));

  bench::Lighting lights;
  for (uint32_t i=0; i<10; ++i) {
    const uint32_t t=2000*i;
    const bool on=i%2==0;
    int start=on?100:28, end=on?28:100;
    assert(lights.step(t,true,on,100,100,28)==start);
    assert(lights.step(t+299,true,on,100,100,28)==start);
    assert(lights.step(t+300,true,on,100,100,28)==start);
    assert(lights.step(t+900,true,on,100,100,28)==end);
  }
  printf("PASS: ten low beam transitions\n");
  std::ofstream(argv[1]) << conn.payload;
  assert(runAction("action=steering-long"));
  assert(runAction("action=stop"));
  can.reject=0x1EE;
  frame(19200);
  assert(bench::buttonBusy(buttonPulse));
  can.reject=-1;
  frame(19230);
  assert(!bench::buttonBusy(buttonPulse) && can.last[0x1EE][0]==0);
  frame(21900);
  assert(setLamp("id=13&on=1"));
  assert(startLampTest("id=1"));
  frame(21950);
  assert(!requestedWarnings && (shownLampStates & 2));
  assert(runAction("action=stop"));
  frame(21990);
  assert(requestedWarnings==warningMask(212) && !(shownLampStates & 2));
  assert(runAction("action=live"));
  assert(!setFuelCalibration("empty=9500&half=4500&full=1024&rightHalf=100"));
  printf("PASS: BC release retry, isolated lamp test and partial calibration refusal\n");

  // Simulate a 12 V disconnect, then a steady stream of successful CAN writes.
  settings.bootSequence=1;
  frame(26000);
  const auto ready=canReadySince;
  assert(ready==26000);
  for (unsigned t=200;t<4000;t+=200) {
    frame(ready+t);
    assert(mode==Mode::Idle);
  }
  frame(ready+4000);
  assert(bootSequenceActive && mode==Mode::SelfTest);
  for (unsigned t=4200;t<=7600;t+=200) {
    out=frame(ready+t);
    if (t==5000) assert(out.speed==234 && out.rpm==7200);
    if (t==6600) assert(out.speed==0 && out.rpm==0);
  }
  assert(mode==Mode::Idle && bootSequenceDone);
  printf("PASS: four-second CAN wait, sweep peak and return\n");

  // Replay each timestamp on the same 1 ms simulated tick. Logs are sampled
  // observations, so hold the last input, including long gaps and timeouts.
  struct Point { unsigned ms; float speed, rpm; int gear; };
  std::ifstream file(argv[2]);
  std::vector<Point> samples;
  Point sample{};
  while (file >> sample.ms >> sample.speed >> sample.rpm >> sample.gear) samples.push_back(sample);
  assert(samples.size()>12 && samples.back().ms>1000);
  std::ofstream trace(argv[3]);
  trace << "period,smooth,received,tx,speed,rpm,speedWord,rpmWord\n";
  settings.bootSequence=0;
  for (int period : {40,33,25,20}) {
    for (int smooth : {0,20,40}) {
      settings.gaugePeriod=period;
      settings.speedSmoothing=settings.rpmSmoothing=smooth/20;
      tick+=5000;
      benchUpdate(game);
      BMWFSeriesCluster testDriver(can,false);
      const auto begin=tick;
      size_t index=0;
      int sends=0;
      for (unsigned t=0; t<=samples.back().ms+80; ++t,++tick) {
        while (index<samples.size() && samples[index].ms<=t) {
          const auto& v=samples[index++];
          const float metres=v.speed/3.6f;
          memcpy(base+12,&metres,4);
          memcpy(base+16,&v.rpm,4);
          base[10]=v.gear;
          receive();
        }
        auto target=benchUpdate(game);
        const auto prior=can.deliveries[0x1A1];
        testDriver.updateWithGame(target);
        if (prior==can.deliveries[0x1A1]) continue;
        assert(t==unsigned(sends*period));
        ++sends;
        assert(target.speed==int(fineSpeed) && target.rpm==int(fineRpm));
        const auto speedWord=cce::read16(can.last[0x1A1].data(),2);
        const auto rpmWord=cce::read16(can.last[0xF3].data(),1);
        assert(speedWord==bench::speedWord(fineSpeed));
        assert(rpmWord==bench::rpmWord(fineRpm,(sends-1)%14,0));
        trace<<period<<','<<smooth<<','<<previousPacket-begin<<','<<t<<','<<fineSpeed<<','
             <<fineRpm<<','<<speedWord<<','<<rpmWord<<'\n';
      }
      assert(sends==int((samples.back().ms+80)/period)+1);
      printf("PASS: %d ms, %d ms smoothing, %d simulated gauge frames\n",period,smooth,sends);
    }
  }
}
