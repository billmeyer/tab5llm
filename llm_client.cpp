#include "llm_client.h"
#include <algorithm>
#include <ArduinoJson.h>
#include "strutil.h"

namespace {

struct ParsedUrl {
  String scheme;
  String host;
  int port = 443;
  String basePath = "/";
};

bool parseBaseUrl(const String& base, ParsedUrl& out) {
  String s = strTrim(base);
  if (s.length() == 0) return false;
  int p = s.indexOf("://");  // ESP32 core 3.x: indexOf returns int, -1 = not found
  if (p < 0) {
    s = "https://" + s;
    p = 6;
  }
  out.scheme = s.substring(0, p);
  String rest = s.substring(p + 3);

  int slash = rest.indexOf('/');
  String hostport = (slash < 0) ? rest : rest.substring(0, slash);
  out.basePath = (slash < 0) ? "/" : rest.substring(slash);

  int colon = hostport.lastIndexOf(':');
  if (colon >= 0) {
    out.host = hostport.substring(0, colon);
    out.port = hostport.substring(colon + 1).toInt();
  } else {
    out.host = hostport;
    out.port = (out.scheme == "http") ? 80 : 443;
  }
  return out.host.length() > 0 && out.port > 0;
}

}  // namespace

void LlmClient::start(const LlmConfig& cfg, const std::vector<ChatMsg>& history, TokenSink sink) {
  _http.end();  // release any previous connection
  _stream = nullptr;
  _state = State::Idle;
  _aborted = false;
  _error = "";
  _lineBuf = "";
  _jsonBuf = "";
  _sseMode = true;
  _sink = std::move(sink);

  ParsedUrl u;
  if (!parseBaseUrl(cfg.base_url, u)) {
    fail("Invalid base URL: " + cfg.base_url);
    return;
  }
  String uri = u.basePath + "/chat/completions";
  String fullUrl = u.scheme + "://" + u.host +
                   ((u.port == 80 || u.port == 443) ? "" : (":" + String(u.port))) + uri;

  // ---- request body -------------------------------------------------------
  JsonDocument doc;
  doc["model"] = cfg.model.c_str();
  doc["stream"] = true;
  doc["max_tokens"] = (int)cfg.max_tokens;
  doc["temperature"] = cfg.temperature;
  JsonArray msgs = doc.createNestedArray("messages");
  auto addMsg = [&](const char* role, const String& content) {
    JsonObject m = msgs.add<JsonObject>();
    m["role"] = role;
    m["content"] = content.c_str();
  };
  if (cfg.system_prompt.length()) addMsg("system", cfg.system_prompt);
  for (const auto& h : history) addMsg(h.role.c_str(), h.content);

  String body;
  serializeJson(doc, body);

  // ---- open connection ----------------------------------------------------
  _useTls = (u.scheme == "https");
  bool ok;
  if (_useTls) {
    _tls.setInsecure();  // no certificate verification — see README
    ok = _http.begin(_tls, fullUrl);
  } else {
    ok = _http.begin(_plain, u.host.c_str(), (uint16_t)u.port, uri.c_str());
  }
  if (!ok) {
    fail("Cannot connect to " + u.host);
    return;
  }
  _stream = _http.getStreamPtr();

  _http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  _http.addHeader("Content-Type", "application/json");
  _http.addHeader("Accept", "text/event-stream, application/json");
  if (cfg.api_key.length()) _http.addHeader("Authorization", "Bearer " + cfg.api_key);

  int status = _http.POST(body);
  if (status < 0) {
    fail(String("Request failed: ") + _http.errorToString(status));
    return;
  }
  if (status != 200) {
    String errBody = _http.getString();
    fail("HTTP " + String(status) + " — " + extractErrorBody(errBody));
    return;
  }

  String ct = _http.header("Content-Type");
  ct.toLowerCase();
  _sseMode = (ct.indexOf("event-stream") >= 0);
  if (!_sseMode) _jsonBuf.reserve(8192);
  _lastActivity = millis();
  _state = State::Streaming;
}

bool LlmClient::poll() {
  if (_state != State::Streaming) return false;

  if (millis() - _lastActivity > LLM_STREAM_IDLE_TIMEOUT_MS) {
    fail("Timed out waiting for the model");
    return true;
  }

  int avail = _stream ? _stream->available() : 0;
  if (avail > 0) {
    uint8_t buf[512];
    int n = std::min<size_t>(avail, sizeof(buf));
    // n <= available(), so every byte is already buffered: no blocking.
    int got = _stream->readBytes(reinterpret_cast<char*>(buf), n);
    if (got > 0) feedBytes(buf, got);
    if (_state != State::Streaming) return true;  // failed while feeding
  }

  bool connClosed = !_http.connected() && avail == 0;
  if (!connClosed) return false;

  if (_sseMode) {
    processLine(_lineBuf);  // flush trailing partial line
    _lineBuf = "";
  } else {
    JsonDocument d;
    if (deserializeJson(d, _jsonBuf.c_str())) {
      fail("Server returned malformed JSON");
    } else {
      const char* content = d["choices"][0]["message"]["content"];
      if (!content) content = d["choices"][0]["text"];
      if (content && _sink) _sink(content, strlen(content));
      else fail("No content in server response");
    }
  }
  if (_state == State::Streaming) _state = State::Done;
  return true;
}

void LlmClient::abort() {
  if (_state != State::Streaming) return;
  _aborted = true;
  _http.end();
  _state = State::Done;
}

void LlmClient::feedBytes(const uint8_t* data, int n) {
  _lastActivity = millis();
  for (int i = 0; i < n; ++i) {
    char c = (char)data[i];
    if (!_sseMode) {
      if (_jsonBuf.length() < 65536) _jsonBuf += c;
      continue;
    }
    if (c == '\n') {
      processLine(_lineBuf);
      _lineBuf = "";
      if (_state != State::Streaming) return;
    } else if (c != '\r') {
      if (_lineBuf.length() > 8192) {
        fail("Malformed stream");
        return;
      }
      _lineBuf += c;
    }
  }
}

void LlmClient::processLine(String line) {
  line = strTrim(line);
  if (line.length() == 0) return;         // blank line between SSE events
  if (line.startsWith(":")) return;        // comment / keep-alive
  if (!line.startsWith("data:")) return;   // event:/id: lines not needed
  String payload = strTrim(line.substring(5));
  if (payload == "[DONE]") {
    _state = State::Done;
    return;
  }

  JsonDocument d;
  if (deserializeJson(d, payload.c_str())) return;  // tolerate non-JSON data lines

  if (d["error"]) {
    String msg = "unknown API error";
    const char* m = d["error"]["message"];
    if (m) msg = m;
    fail("API error: " + msg);
    return;
  }

  JsonVariant delta = d["choices"][0]["delta"];
  const char* content = nullptr;
  if (delta) content = delta["content"];
  if (!content) content = d["choices"][0]["text"];  // completions-style fallback
  if (content && *content && _sink) _sink(content, strlen(content));
}

String LlmClient::extractErrorBody(String body) {
  body = strTrim(body);
  JsonDocument d;
  if (!deserializeJson(d, body.c_str())) {
    const char* m = d["error"]["message"];
    if (m) return String(m);
  }
  if (body.length() > 300) body = body.substring(0, 300) + "...";
  return body.isEmpty() ? "(no error detail)" : body;
}

void LlmClient::fail(const String& msg) {
  if (_state == State::Failed) return;
  _state = State::Failed;
  _error = msg;
  _http.end();
}
