#pragma once

// ---------------------------------------------------------------------------
// Build-time defaults for Tab5 LLM Chat.
//
//   1. Copy this file next to it:      cp secrets.example.h secrets.h
//   2. Fill in your values below.
//   3. Rebuild and flash.
//
// "secrets.h" is git-ignored, so nothing secret ever enters the repository —
// but the values ARE baked into the firmware binary. Only do this for
// hardware you control: anyone holding a copy of the .bin can extract them.
//
// Precedence at every boot:
//   NVS (entered on-device via /config)  >  secrets.h  >  built-in defaults
// So anything you change later on screen keeps winning across reflashes, and
// an empty value here simply falls through to the next level.
//
// With WiFi + API values filled in, a fresh device skips the entire setup:
// it connects to your network and goes straight to chat.
// ---------------------------------------------------------------------------

#ifndef WIFI_SSID_DEFAULT
#define WIFI_SSID_DEFAULT ""   // e.g. "MyHomeNetwork"
#endif

#ifndef WIFI_PASS_DEFAULT
#define WIFI_PASS_DEFAULT ""   // e.g. "my-wifi-password"
#endif

#ifndef API_BASE_URL_DEFAULT
#define API_BASE_URL_DEFAULT "https://api.openai.com/v1"  // or "http://192.168.1.50:11434/v1" for local servers
#endif

#ifndef MODEL_NAME_DEFAULT
#define MODEL_NAME_DEFAULT "gpt-4o-mini"                  // or "llama3.1", "qwen2.5", ...
#endif

#ifndef API_TOKEN_DEFAULT
#define API_TOKEN_DEFAULT ""   // e.g. "sk-..." (leave empty for local servers that need no key)
#endif

// Optional — override the built-in system prompt too:
// #define SYSTEM_PROMPT_DEFAULT "You are a terse assistant."
