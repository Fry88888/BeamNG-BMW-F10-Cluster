// Included inside BenchFeatures' anonymous namespace after canPerform().
#pragma once

bool prepareSweep(const struct mg_str& body) {
  benchshow::Sweep candidate;
  if (mg_http_var(body, mg_str("curve")).buf || mg_http_var(body, mg_str("duration")).buf ||
      mg_http_var(body, mg_str("amplitude")).buf) {
    if (!readInteger(body, "curve", 0, 2, candidate.curve) ||
        !readInteger(body, "duration", 2000, 8000, candidate.duration) ||
        !readInteger(body, "amplitude", 30, 100, candidate.amplitude)) return false;
  }
  sweep = candidate;
  return true;
}

// The browser sends only named lowercase ASCII fields and decimal integers.
// Requiring all fields and an exact count rejects extras and duplicate keys.
int showFieldCount(const struct mg_str& body) {
  if (!body.buf || !body.len || body.len > 192) return 0;
  int fields = 1;
  for (size_t i = 0; i < body.len; ++i) {
    const char c = body.buf[i];
    if (c == '&') ++fields;
    else if (c != '=' && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9')) return 0;
  }
  return fields;
}

void serveShow(mg_connection* connection, const struct mg_str& body) {
  const char* plain = "Content-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\n";
  auto reject = [=](const char* why, int code = 400) {
    mg_http_reply(connection, code, plain, "%s", why);
  };
  const int fields = showFieldCount(body);
  char action[8];
  if (!fields || mg_http_get_var(&body, "action", action, sizeof(action)) <= 0)
    return reject("演出请求无效");
  const unsigned long now = millis();
  if (fields == 1 && std::strcmp(action, "start") == 0) {
    if (!canPerform()) {
      const char* reason = actionError;
      actionError = nullptr;
      return reject(reason ? reason : "当前控制权冲突", 409);
    }
    const int id = show.begin(now, random(benchshow::maxId));
    if (!id) return reject("已有演出会话", 409);
    start(Mode::Show, now);
    mg_http_reply(connection, 200, "Content-Type: application/json\r\nCache-Control: no-store\r\n",
                  "{\"session\":%d}", id);
    return;
  }

  int session;
  if (!readInteger(body, "session", 1, benchshow::maxId, session)) return reject("演出会话号无效");
  if (mode != Mode::Show || session != show.id()) return reject("演出已结束或切换", 409);
  if (fields == 2 && std::strcmp(action, "stop") == 0) {
    start(Mode::Idle, now);
  } else if (fields == 11 && std::strcmp(action, "frame") == 0) {
    if (liveInput() || manualLocked || manualOverride || activeLampTest >= 0 || show.expired(now)) {
      start(Mode::Idle, now);
      return reject("控制权已交还或演出超时", 409);
    }
    int seq, ms;
    benchshow::Frame f;
    if (!readInteger(body, "seq", 1, benchshow::maxId, seq) ||
        !readInteger(body, "ms", 0, 86400000, ms) ||
        !readInteger(body, "speed", 0, 100, f.speed) ||
        !readInteger(body, "rpm", 0, 100, f.rpm) ||
        !readInteger(body, "oil", 0, 100, f.oil) ||
        !readInteger(body, "fuel", 0, 100, f.fuel) ||
        !readInteger(body, "light", 0, 100, f.light) ||
        !readInteger(body, "group", 0, 4, f.group) ||
        !readInteger(body, "accent", 0, 2, f.accent)) return reject("演出参数超出范围");
    if (!show.accept(now, session, seq, ms, f)) return reject("演出帧已过期，请重新播放", 409);
  } else return reject("演出字段无效");
  mg_http_reply(connection, 200, plain, "OK");
}
