#include "llm_client.h"
#include <M5Unified.h>
#include <WiFi.h>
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

// First line of a chunked body: hex size, optionally followed by ";ext=val".
// No valid JSON document or SSE stream starts with such a bare hex line.
bool isChunkSizeLine(const String& s) {
  if (s.length() == 0 || s.length() > 16) return false;
  int semi = s.indexOf(';');
  String hex = (semi >= 0) ? s.substring(0, semi) : s;
  if (hex.length() == 0 || hex.length() > 8) return false;
  for (unsigned i = 0; i < hex.length(); ++i) {
    char c = hex[i];
    bool h = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!h) return false;
  }
  return true;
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
  _sniffed = false;
  _frame = Frame::Unknown;
  _prologue = "";
  _chunkSt = ChunkSt::Size;
  _chunkLeft = 0;
  _chunkHex = "";
  _bytesRx = 0;
  _dataLines = _otherLines = _dropLines = _parseFails = _tokAnswer = _tokThink = 0;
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

  // First-byte clock starts now, before POST(): begin()/POST() block until the
  // response headers arrive, and that wait counts against the same budget.
  _lastActivity = millis();

  // Resolve the name up front: HTTPClient reports *any* connect() failure —
  // including DNS timeouts and mDNS misses — as "connection refused", which
  // is useless for diagnosis. Note: bare single-label names ("ai1") are NOT
  // resolved via mDNS by lwIP; use "ai1.local" or a plain IP address.
  IPAddress ip;
  if (!WiFi.hostByName(u.host.c_str(), ip)) {
    fail("Could not resolve '" + u.host + "' — use the machine's IP, or append .local for mDNS names");
    return;
  }

  bool ok;
  if (_useTls) {
    _tls.setInsecure();  // no certificate verification — see README
    ok = _http.begin(_tls, fullUrl);
  } else {
    ok = _http.begin(_plain, u.host.c_str(), (uint16_t)u.port, uri.c_str());
  }
  if (!ok) {
    fail("Cannot connect to " + u.host + " (" + ip.toString() + ":" + String(u.port) + ")");
    return;
  }

  _http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  _http.setAcceptEncoding("identity");  // never gzip: we parse the raw body
  _http.collectAllHeaders();            // by default HTTPClient drops response headers
  _http.addHeader("Content-Type", "application/json");
  _http.addHeader("Accept", "text/event-stream, application/json");
  if (cfg.api_key.length()) _http.addHeader("Authorization", "Bearer " + cfg.api_key);

  int status = _http.POST(body);
  if (status < 0) {
    fail(String("Request failed: ") + _http.errorToString(status) +
         " (" + u.host + " → " + ip.toString() + ":" + String(u.port) + ")");
    return;
  }
  if (status != 200) {
    String errBody = _http.getString();
    fail("HTTP " + String(status) + " — " + extractErrorBody(errBody));
    return;
  }

  // Only valid now: getStreamPtr() returns nullptr until the connection exists,
  // and begin() does not connect — POST() above did.
  _stream = _http.getStreamPtr();
  if (!_stream) {
    fail("No response stream");
    return;
  }

  String ct = _http.header("Content-Type");
  ct.toLowerCase();
  _sseMode = (ct.indexOf("event-stream") >= 0);
  String te = _http.header("Transfer-Encoding");
  te.toLowerCase();
  if (te.indexOf("chunked") >= 0) _frame = Frame::Chunked;  // header fast path
  if (!_sseMode) _jsonBuf.reserve(8192);
  M5_LOGI("LLM: stream open %s:%d, HTTP %d, Content-Type=%s, TE=%s", u.host.c_str(), u.port,
          status, ct.c_str(), te.c_str());
  _state = State::Streaming;
}

bool LlmClient::poll() {
  if (_state != State::Streaming) return false;

  // Ctrl+C: abort() dropped the connection; finish cleanly so the UI unlocks.
  if (_aborted) {
    M5_LOGI("LLM: stream aborted after %u bytes", _bytesRx);
    _state = State::Done;
    return true;
  }

  // Two-phase timeout: the first token can be slow (model load, queue), but a
  // stream that has started and then stalls is broken.
  const bool waitingFirst = (_bytesRx == 0);
  const uint32_t budget = waitingFirst ? LLM_FIRST_BYTE_TIMEOUT_MS
                                       : LLM_STREAM_IDLE_TIMEOUT_MS;
  if (millis() - _lastActivity > budget) {
    fail("Timed out after " + String(budget / 1000) + " s" +
         (waitingFirst ? " waiting for the first token" : " between tokens"));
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
  M5_LOGI("LLM: stream closed after %u B — %u data lines, %u other, %u framing drops, "
          "%u tok (%u answer / %u thinking), %u bad JSON",
          _bytesRx, _dataLines, _otherLines, _dropLines, _tokAnswer + _tokThink, _tokAnswer,
          _tokThink, _parseFails);

  if (_sseMode) {
    processLine(_lineBuf);  // flush trailing partial line
    _lineBuf = "";
  } else {
    String body = strTrim(_jsonBuf);
    if (body.length() == 0) {
      fail("Empty response body");
    } else {
      JsonDocument d;
      if (deserializeJson(d, body.c_str())) {
        M5_LOGI("LLM: JSON parse failed; body starts: %.160s", body.c_str());
        fail("Server returned malformed JSON");
      } else {
        const char* content = d["choices"][0]["message"]["content"];
        if (!content) content = d["choices"][0]["text"];
        if (content && _sink) _sink(content, strlen(content), false);
        else fail("No content in server response");
      }
    }
  }
  if (_state == State::Streaming) _state = State::Done;
  return true;
}

void LlmClient::abort() {
  if (_state != State::Streaming) return;
  _aborted = true;
  _http.end();  // poll() sees _aborted and finishes the stream (Done) there
}

void LlmClient::feedBytes(const uint8_t* data, int n) {
  if (_bytesRx == 0) M5_LOGI("LLM: first byte after %u ms", millis() - _lastActivity);
  _bytesRx += (uint32_t)n;
  _lastActivity = millis();

  for (int i = 0; i < n; ++i) {
    char c = (char)data[i];

    if (_frame == Frame::Unknown) {
      // Hold raw bytes until the first line is complete (or clearly not a
      // chunk-size line), then decide the framing from the content.
      _prologue += c;
      int nl = _prologue.indexOf('\n');
      if (nl < 0 && _prologue.length() < 24) continue;
      String firstLine = strTrim(nl >= 0 ? _prologue.substring(0, nl) : _prologue);
      _frame = isChunkSizeLine(firstLine) ? Frame::Chunked : Frame::Plain;
      if (_frame == Frame::Chunked)
        M5_LOGI("LLM: chunked framing detected in body (no Transfer-Encoding header)");
      String held = _prologue;
      _prologue = "";
      for (unsigned j = 0; j < held.length(); ++j) {
        if (_frame == Frame::Chunked && !_sseMode) dechunk(held[j]);
        else feedClean(held[j]);
      }
      continue;
    }

    // Framing decided. Byte-counted dechunking is only trusted for non-SSE
    // bodies: some servers (observed in the wild) emit extra CRLFs around
    // chunks, which desyncs a counting parser. SSE bodies get a structural
    // line filter instead (see feedSseChunked).
    if (_frame == Frame::Chunked && !_sseMode) dechunk(c);
    else feedClean(c);
  }
}

void LlmClient::feedClean(char c) {
  if (_sseMode) {
    if (_frame == Frame::Chunked) feedSseChunked(c);
    else feedSse(c);
    return;
  }
  if (_jsonBuf.length() < 65536) _jsonBuf += c;

  // Some servers send an SSE body regardless of the declared Content-Type.
  // Sniff the first line: "data:" / "event:" / ":" can never start a valid
  // JSON document, so this cannot false-positive on real JSON responses.
  if (!_sniffed && (_jsonBuf.indexOf('\n') >= 0 || _jsonBuf.length() >= 12)) {
    _sniffed = true;
    String head = strTrim(_jsonBuf.substring(0, 12));
    if (head.startsWith("data:") || head.startsWith("event:") || head.startsWith(":")) {
      M5_LOGI("LLM: body looks like SSE despite Content-Type — switching parser");
      _sseMode = true;
      String buffered = _jsonBuf;
      _jsonBuf = "";
      for (unsigned i = 0; i < buffered.length(); ++i) feedSse(buffered[i]);
    }
  }
}

void LlmClient::feedSse(char c) {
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

void LlmClient::feedSseChunked(char c) {
  // Line-based: a chunk-size line is bare hex (optionally ";ext"), which no
  // SSE content line ("data:"/"event:"/":" /blank) can ever be. Dropping such
  // lines — plus the stray CRLFs some servers add around chunks — is immune
  // to framing byte-count mismatches.
  if (c == '\n') {
    if (isChunkSizeLine(strTrim(_lineBuf))) {
      ++_dropLines;
      if (_dropLines <= 3) M5_LOGI("LLM: drop framing line '%.24s'", strTrim(_lineBuf).c_str());
    } else {
      processLine(_lineBuf);
    }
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

void LlmClient::dechunk(char c) {
  switch (_chunkSt) {
    case ChunkSt::Size:
      if (c == '\r') break;
      if (c == '\n') {
        // strtoul stops at a ';' chunk-extension; 0 = final chunk.
        _chunkLeft = strtoul(_chunkHex.c_str(), nullptr, 16);
        _chunkHex = "";
        _chunkSt = (_chunkLeft > 0) ? ChunkSt::Data : ChunkSt::Size;
      } else {
        _chunkHex += c;
      }
      break;
    case ChunkSt::Data:
      feedClean(c);
      if (_state != State::Streaming) return;  // failed while feeding
      if (--_chunkLeft == 0) _chunkSt = ChunkSt::PostCrlf;
      break;
    case ChunkSt::PostCrlf:
      if (c == '\n') _chunkSt = ChunkSt::Size;  // skip the CRLF after chunk data
      break;
  }
}

void LlmClient::processLine(String line) {
  line = strTrim(line);
  if (line.length() == 0) return;         // blank line between SSE events
  if (line.startsWith(":")) return;        // comment / keep-alive
  if (!line.startsWith("data:")) { ++_otherLines; return; }  // event:/id: lines
  ++_dataLines;
  String payload = strTrim(line.substring(5));
  if (payload == "[DONE]") {
    M5_LOGI("LLM: stream complete ([DONE])");
    _state = State::Done;
    return;
  }

  JsonDocument d;
  DeserializationError err = deserializeJson(d, payload.c_str());
  if (err) {  // tolerate non-JSON data lines, but report the first few
    ++_parseFails;
    if (_parseFails <= 3) {
      uint32_t tl = payload.length();
      String tail = tl > 40 ? payload.substring(tl - 40) : payload;
      M5_LOGI("LLM: bad JSON #%u (%s) len=%u head:'%.80s' tail:'%s'", _parseFails, err.c_str(),
              tl, payload.c_str(), tail.c_str());
    }
    return;
  }

  if (d["error"]) {
    String msg = "unknown API error";
    const char* m = d["error"]["message"];
    if (m) msg = m;
    fail("API error: " + msg);
    return;
  }

  JsonVariant delta = d["choices"][0]["delta"];
  const char* content = nullptr;
  const char* reasoning = nullptr;
  if (delta) {
    content = delta["content"];
    reasoning = delta["reasoning_content"];  // hybrid "thinking" models
  }
  if (!content) content = d["choices"][0]["text"];  // completions-style fallback
  if (content && *content && _sink) {
    ++_tokAnswer;
    _sink(content, strlen(content), false);
  } else if (reasoning && *reasoning && _sink) {
    ++_tokThink;
    _sink(reasoning, strlen(reasoning), true);
  }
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
