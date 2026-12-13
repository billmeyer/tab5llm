#pragma once

// ---------------------------------------------------------------------------
// LlmClient — OpenAI-compatible /chat/completions with stream:true.
//
// A small state machine driven from the main loop (no tasks, no blocking):
//   start()  → opens the request, sends the full conversation
//   poll()   → read whatever arrived, parse SSE lines, feed tokens to the sink
//   abort()  → user cancel (Ctrl+C)
// Works with https:// and plain http:// base URLs (local servers such as
// Ollama/LM Studio/vLLM). TLS certificates are NOT verified by default so
// self-hosted endpoints just work; see README for the trade-off.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <functional>
#include <vector>
#include "config.h"

struct LlmConfig {
  String base_url;      // e.g. "https://api.openai.com/v1"
  String api_key;
  String model;
  String system_prompt;
  uint32_t max_tokens = LLM_MAX_TOKENS;
  float temperature = LLM_TEMPERATURE;
};

struct ChatMsg {
  String role;     // "system" | "user" | "assistant"
  String content;
};

class LlmClient {
 public:
  // `reasoning` marks tokens from hybrid "thinking" models
  // (delta.reasoning_content instead of delta.content).
  using TokenSink = std::function<void(const char*, size_t, bool)>;
  enum class State { Idle, Streaming, Done, Failed };

  void start(const LlmConfig& cfg, const std::vector<ChatMsg>& history, TokenSink sink);
  // Advance the stream. Returns true when state becomes terminal (Done/Failed).
  bool poll();
  void abort();  // user cancel → terminal Done with wasAborted() == true

  State state() const { return _state; }
  bool wasAborted() const { return _aborted; }
  const String& errorText() const { return _error; }

 private:
  void feedBytes(const uint8_t* data, int n);
  void feedClean(char c);      // one body byte (framing stripped or absent)
  void feedSse(char c);        // SSE line assembly, unframed body
  void feedSseChunked(char c); // SSE over chunked: drops framing lines structurally
  void dechunk(char c);        // Transfer-Encoding: chunked state machine (JSON bodies)
  void processLine(String line);
  void fail(const String& msg);
  static String extractErrorBody(String body);

  State _state = State::Idle;
  bool _aborted = false;
  String _error;

  HTTPClient _http;
  WiFiClientSecure _tls;
  WiFiClient _plain;
  NetworkClient* _stream = nullptr;  // response body stream (valid after begin)
  bool _useTls = false;
  bool _sseMode = true;
  bool _sniffed = false;   // first-line content sniff done

  // Body framing. Some servers send chunked framing WITHOUT a
  // Transfer-Encoding header, so it is detected from the content itself:
  // the first line of a chunked body is a hex size, which no valid JSON or
  // SSE document starts with.
  enum class Frame { Unknown, Chunked, Plain };
  Frame _frame = Frame::Unknown;
  String _prologue;        // raw bytes held while framing is undetermined

  enum class ChunkSt { Size, Data, PostCrlf };
  ChunkSt _chunkSt = ChunkSt::Size;
  uint32_t _chunkLeft = 0;
  String _chunkHex;

  String _lineBuf;    // partial SSE line
  String _jsonBuf;    // full body for non-streaming responses
  uint32_t _lastActivity = 0;  // request start, then last body byte
  uint32_t _bytesRx = 0;       // response body bytes received (0 = still waiting)
  TokenSink _sink;

  // Stream diagnostics — logged when the stream closes.
  uint32_t _dataLines = 0;     // SSE "data:" lines processed
  uint32_t _otherLines = 0;    // non-empty lines that were not "data:" (not counted above)
  uint32_t _dropLines = 0;     // chunk-framing lines dropped by the filter
  uint32_t _parseFails = 0;    // data lines that were not valid JSON
  uint32_t _tokAnswer = 0;     // tokens emitted as answer content
  uint32_t _tokThink = 0;      // tokens emitted as reasoning content
};
