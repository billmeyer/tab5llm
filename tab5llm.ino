/**
 * Tab5 LLM Chat — streaming chat agent for M5Stack Tab5 + Tab5 Keyboard (A164).
 *
 * Type a prompt on the physical keyboard, press Enter, and the reply streams in
 * live from any OpenAI-compatible /chat/completions endpoint. WiFi + API
 * settings are entered on-screen at first boot and persisted in NVS.
 *
 * Arduino IDE: Tools > Board > "M5Tab5" (M5Stack board package). See README.md.
 */

#include "app.h"  // pulls in M5Unified, keyboard driver, UI, LLM client, config

static App app;

void setup() { app.begin(); }

void loop() { app.loop(); }
