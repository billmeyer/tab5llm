#pragma once

// ---------------------------------------------------------------------------
// Tab5 LLM Chat — compile-time configuration
// ---------------------------------------------------------------------------

// M5Unit-KEYBOARD supports several keyboard units; select the Tab5 one (A164).
// Must be defined before including <M5UnitUnifiedKEYBOARD.h>.
#ifndef USING_UNIT_TAB5_KEYBOARD
#define USING_UNIT_TAB5_KEYBOARD
#endif

// Optional build-time defaults: copy "secrets.example.h" to "secrets.h"
// (git-ignored) and fill it in. Macros defined there override the built-in
// defaults below, so a fresh device can skip the on-device setup entirely.
// Anything later changed on screen is stored in NVS and always wins.
#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Defaults offered by the on-device setup screens (changeable at runtime).
#ifndef WIFI_SSID_DEFAULT
#define WIFI_SSID_DEFAULT ""
#endif
#ifndef WIFI_PASS_DEFAULT
#define WIFI_PASS_DEFAULT ""
#endif
#ifndef API_BASE_URL_DEFAULT
#define API_BASE_URL_DEFAULT  "https://api.openai.com/v1"
#endif
#ifndef MODEL_NAME_DEFAULT
#define MODEL_NAME_DEFAULT    "gpt-4o-mini"
#endif
#ifndef SYSTEM_PROMPT_DEFAULT
#define SYSTEM_PROMPT_DEFAULT \
  "You are a helpful assistant running on a small 5-inch tablet with a physical keyboard. " \
  "Keep answers concise and use markdown (lists, code blocks) when it helps."
#endif
#ifndef API_TOKEN_DEFAULT
#define API_TOKEN_DEFAULT ""
#endif

// Conversation / input limits
#define MAX_INPUT_CHARS        200   // characters accepted in the prompt line
#define MAX_HISTORY_MESSAGES   60    // chat messages resent with each request
#define MAX_HISTORY_CHARS      48000 // soft cap on total history size (chars)
#define MAX_TRANSCRIPT_LINES   3000  // rendered lines kept in memory

// LLM request parameters
// Reasoning ("thinking") models spend part of this budget on chain-of-thought
// before the answer — keep it generous, or the answer never arrives. The
// device renders the thinking dimmed, so a long budget stays readable.
#define LLM_MAX_TOKENS             4096
#define LLM_TEMPERATURE            0.7f
#define WIFI_CONNECT_TIMEOUT_MS    20000
#define LLM_FIRST_BYTE_TIMEOUT_MS 300000  // budget until the first token (model cold-start)
#define LLM_STREAM_IDLE_TIMEOUT_MS 90000  // fail if no further tokens arrive for this long
