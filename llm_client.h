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
  using TokenSink = std::function<void(const char*, size_t)>;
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

  String _lineBuf;    // partial SSE line
  String _jsonBuf;    // full body for non-streaming responses
  uint32_t _lastActivity = 0;
  TokenSink _sink;
};
