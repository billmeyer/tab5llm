# Tab5 LLM Chat

A streaming LLM chat agent for the [M5Stack Tab5](https://docs.m5stack.com/en/core/Tab5)
with the [Tab5 Keyboard (A164)](https://shop.m5stack.com/products/keyboard-for-tab5).

Type a prompt on the physical keyboard, press **Enter**, and the reply streams in live
from any **OpenAI-compatible** `/chat/completions` endpoint (OpenAI, Ollama, LM Studio,
vLLM, …). The conversation keeps its full context until you `/clear`.

```
┌────────────────────────────────────────────────────────────┐
│ Tab5 LLM · gpt-4o-mini        ● streaming   msgs 12   ▂▄▆█ │
├────────────────────────────────────────────────────────────┤
│ Assistant                                                  │
│ Here is a quick way to debounce keys on the P4:            │
│ [cpp]                                                      │
│ bool stable = (millis() - lastChange > 20);                │
│ …                                                          │
│ You                                                        │
│ What about jitter?                                         │
│ Assistant                                                  │
│ Jitter is handled by the same threshold…                   │
├────────────────────────────────────────────────────────────┤
│ > what about jitter?_                                      │
│ [Enter] send   [arrows / Bksp / Del] edit          18/200 │
└────────────────────────────────────────────────────────────┘
```

## Hardware

| Part | Notes |
| --- | --- |
| M5Stack Tab5 (C145) | ESP32-P4 + ESP32-C6 WiFi-6, 16 MB flash, 32 MB PSRAM, 5" 1280×720 display |
| Tab5 Keyboard (A164) | Plugs into the **Ext.Port1** connector on the back of the Tab5. Talks I²C (SDA=G0, SCL=G1, INT=G50) — no USB cable needed. |

## Build & flash (Arduino IDE)

1. Install [Arduino IDE 2.x](https://docs.m5stack.com/en/arduino/arduino_ide).
2. **File → Preferences → Additional boards manager URLs**, add:
   `https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json`
3. **Tools → Board → Boards Manager** → search **M5Stack** → install the board package.
4. Select board **M5Tab5**.
5. **Libraries** (Library Manager), install/update all of these to their latest versions:
   - `M5Unified` (≥ 0.3.1 — current line; pulls in M5GFX)
   - `M5GFX` (≥ 0.3.1, auto-installed as an M5Unified dependency)
   - `M5UnitUnified`
   - `M5Unit-KEYBOARD` (driver for the A164 keyboard)
   - `ArduinoJson` (v7)

   > **Note:** this sketch targets the current M5GFX 0.3.x API
   > (`lgfx::IFont` font objects, RGB565-in/RGB888-out color conversion).
   > If you keep an older M5Unified/M5GFX pair (0.2.x), the font declarations in
   > `theme.h` / `markdown.h` will need adjusting.
6. Open this folder (`tab5llm.ino`) and **Upload**.
   - Port not showing? Hold the Tab5 power button until the green LED blinks, then
     release (download mode). USB-C data cable required.
   - Serial monitor: 115200 baud (USB CDC on the Type-C port).

### Optional: bake in WiFi + API credentials

To skip the setup screens on first boot entirely, copy `secrets.example.h` to
`secrets.h` (same folder) and fill in your values before building:

```sh
cp secrets.example.h secrets.h   # then edit
```

`secrets.h` is git-ignored — nothing secret enters the repo. Available macros:
`WIFI_SSID_DEFAULT`, `WIFI_PASS_DEFAULT`, `API_BASE_URL_DEFAULT`,
`MODEL_NAME_DEFAULT`, `API_TOKEN_DEFAULT` (and optionally
`SYSTEM_PROMPT_DEFAULT`). Leave any of them empty to fall back to the built-in
default or the on-device entry screen.

> **Precedence:** values entered on screen (`/config`) are stored in NVS and
> always win over `secrets.h`, even after reflashing — so build-time values are
> a first-boot convenience, not a lock-in.
>
> **Caution:** the values are compiled into the firmware binary. Anyone with a
> copy of the `.bin` can extract them, so only bake in credentials for hardware
> you control (and prefer a scoped/revocable API key).

With WiFi + API fields filled in, a fresh device connects and goes straight to
chat; with only some filled in, it stops at the first missing screen.

## First boot

1. **WiFi** — enter SSID, then password (masked). Credentials are saved to NVS;
   on later boots the app connects automatically and skips straight to chat.
2. **API setup** — each field is prefilled with its current/default value, so a plain
   **Enter** accepts it:
   - *Base URL* — endpoint root without `/chat/completions`
     (default `https://api.openai.com/v1`; e.g. `http://192.168.1.50:11434/v1` for Ollama)
   - *API key* — masked; sent as `Authorization: Bearer <key>`; empty keeps the saved key
   - *Model* — e.g. `gpt-4o-mini`, `llama3.1`
   - *System prompt* — prepended to every conversation
3. You land in the chat with a welcome message.

## Usage

**Keys** (Character mode — Sym/Aa are handled by the keyboard firmware):

| Key | Action |
| --- | --- |
| `Enter` | Send the prompt / confirm a setup field |
| `Bksp` | Delete character before the caret |
| `Del` | Delete character at the caret |
| `←` / `→` | Move the caret (Home/End jump to line ends) |
| `Aa` / `Sym` | Case toggle / symbol layer |
| `Ctrl+C` | Stop a streaming reply (partial answer is kept in context) |

**Slash commands** (type as a prompt):

| Command | Effect |
| --- | --- |
| `/clear` | Drop all conversation context and the transcript |
| `/help` | Show this key/command reference on screen |
| `/config` | Re-enter API settings (base URL, key, model, prompt) |
| `/config wifi` | Re-enter the WiFi network |
| `/model <name>` | Switch model without full config (persisted) |

**Touch**: drag on the transcript to scroll; it auto-follows the bottom while streaming.
Tapping does nothing else.

**Keyboard LED** (left): green pulse = streaming · yellow pulse = connecting ·
orange = offline · dim blue = idle/setup.

## Notes & limitations

- **TLS is not verified** (`WiFiClientSecure::setInsecure()`). This makes self-hosted
  and local endpoints (Ollama/LM Studio over plain `http://` also works) just work, but
  means the API key travels over unverified TLS for `https://` hosts. Fine on a trusted
  LAN; be aware of it for public endpoints.
- **NVS strings** are capped around 480 characters each (system prompt, base URL, …).
- **`String::substring` portability trap**: the M5Stack/ESP32 core overrides the
  two-argument form as `substring(beginIndex, endIndex)`, where standard Arduino
  uses `substring(beginIndex, length)`. The two only agree when the start index
  is 0. `strTrim()` in `strutil.h` is written to avoid two-arg calls with a
  non-zero start for this reason — keep it that way if you touch it.
- **Context caps**: history is limited to 60 messages / ~48k characters (oldest dropped
  first) — see `config.h`. Adjust `LLM_MAX_TOKENS` there if your model needs more.
- **Markdown** support: `#` headings, `**bold**`, `*italic*`, `` `inline code` ``,
  fenced ``` code blocks, `[links](url)` (text only). Tables and images render as raw text.
- **Reasoning ("thinking") models** (e.g. Qwen3/`-A3B` hybrids) stream a chain-of-thought in
  `delta.reasoning_content` before the real answer. That thinking is shown dimmed under a
  `Thinking…` marker; the answer follows under an `Assistant` label. Only the answer is kept
  in context. If a model exhausts the token budget while still thinking, you'll see
  `(stopped while thinking - no answer was produced)` — raise `LLM_MAX_TOKENS` in `config.h`.
- The keyboard must be seated in Ext.Port1 before boot; if it isn't detected the app
  shows an error screen instead of starting chat.

## Project layout

| File | Purpose |
| --- | --- |
| `tab5llm.ino` | Sketch entry point (`setup`/`loop`) |
| `app.h` / `app_core.cpp` / `app_chat.cpp` | State machine: boot → setup → chat, streaming orchestration |
| `keyboard_input.*` | Tab5 Keyboard (A164) driver wrapper, Character mode + status LED |
| `input_line.*` | Single-line text buffer fed by keyboard events |
| `llm_client.*` | Non-blocking HTTPS/HTTP client, SSE parser for `/chat/completions` |
| `markdown.*` | Basic markdown → styled, wrapped visual lines |
| `transcript.*` | Scrollable rendered-line store + drawer (touch follow/auto-scroll) |
| `chat_ui.*` | Layout, header bar, input box, setup entry screens |
| `settings.*` | NVS persistence for WiFi + API credentials |
| `secrets.example.h` | Template for `secrets.h` — optional build-time defaults (git-ignored) |
| `theme.h` | Colors and fonts |
| `config.h` | Compile-time defaults and limits |

## Troubleshooting

- **"Keyboard not detected"** — reseat the keyboard in Ext.Port1; make sure
  `M5Unit-KEYBOARD` and `M5UnitUnified` are the latest releases; check serial log for
  I²C errors. The keyboard's right LED should turn purple (Character mode) at boot.
- **Black screen / reboot loop** — make sure you have the current `M5Unified` +
  `M5GFX` pair (≥ 0.3.x); older releases lack the Tab5 ST7123/ST7121
  screen-reset handling.
- **WiFi never connects** — the Tab5 radio is an ESP32-C6 over SDIO; the Arduino core
  handles it transparently, but a flaky network can time out after 20 s. Press Enter to
  retry or `Ctrl+C` to change the network.
- **HTTP 401/403** — wrong API key or endpoint that doesn't accept `Bearer` auth;
  re-check with `/config`.
- **Slow first token** — normal for big models; `Ctrl+C` aborts any time.
- **Noisy `#pragma message` build notes** ("Using RMT v2", "ADC supported", …) —
  these come from the M5 libraries and are informational, not warnings or errors;
  they don't affect the firmware.
