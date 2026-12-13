# ♟️ ESP32 Chess Game — v2.0

**لعبة شطرنج كاملة باستخدام ESP32 وشاشة TFT وجويستيك**

A complete chess game for the ESP32 with a colour TFT screen and a joystick. Play against a real chess engine, against a friend on the same device, or against your phone over Wi-Fi.

---

## ✨ المميزات | Features

| | |
|---|---|
| 🧠 **محرك شطرنج حقيقي** | Alpha-Beta search with iterative deepening, capture search, and piece-square evaluation. Three levels: EASY / MEDIUM / HARD |
| 👥 **3 أوضاع لعب** | VS Computer · 2 Players (3 board views) · VS Phone over Wi-Fi |
| ⏱️ **مؤقت** | No timer, 1, 3, 5 or 10 minutes per side |
| 📜 **القواعد الكاملة** | Castling, en passant, promotion, check, checkmate, stalemate |
| 🤝 **قواعد التعادل** | Threefold repetition, 50-move rule, insufficient material, timeout |
| 💾 **حفظ تلقائي** | The game is saved after every move and resumes after power-off |
| 🔍 **مراجعة المباراة** | Move history (with `x`, `+`, `#`), captured pieces, and step-through review of recent positions |
| 📱 **صفحة جوال** | Legal-move hints, promotion picker, live clocks, last-move highlight |
| 🎯 **معايرة الجويستيك** | Auto-calibrates the stick centre at boot, so slight drift no longer moves the cursor |
| ⚡ **رسم سريع** | Only the squares that changed are redrawn when the cursor moves (no flicker) |

---

## المكونات | Components

- ESP32
- TFT Display (ST7735, 128×160)
- Joystick (analog + push button)
- أسلاك توصيل | Jumper Wires

## التوصيلات | Wiring

### شاشة TFT | TFT Display

| TFT Pin | ESP32 GPIO |
|---|---:|
| CS | 17 |
| DC | 16 |
| RST | 21 |
| SCLK | 18 |
| MOSI | 23 |
| VCC | 3.3V |
| GND | GND |
| LED | 3.3V |

### عصا التحكم | Joystick

| Joystick Pin | ESP32 GPIO |
|---|---:|
| VRX | 34 |
| VRY | 35 |
| SW | 25 |
| VCC | 3.3V |
| GND | GND |

> **Tip:** leave the joystick centred while the ESP32 boots — it calibrates its resting position during startup.

---

## 🎮 التحكم | Controls

| Action | Result |
|---|---|
| Move stick | Move the cursor / move through menu items (VRX = up/down, VRY = left/right) |
| **Short press** | Select a piece → confirm the move. In menus: confirm. |
| **Long press (2 s)** in a game | Open the move history. Short press then cycles: history → captured pieces → review → board |
| **Long press (2 s)** in a menu | Go back one step |
| **Long press (2 s)** inside history / captured / review | ⚠️ Return to the main menu (ends the current game and clears the saved game) |

During review, move the stick up/down to step through positions.

---

## 🕹️ أوضاع اللعب | Game Modes

### 1) VS Computer
Choose a **difficulty**, then which colour the **bot** plays (white / black / random), then a **timer**.

| Level | How it plays |
|---|---|
| EASY | Looks 1 move ahead, plays loose moves, and sometimes a completely random one |
| MEDIUM | Looks 2 moves ahead with capture search |
| HARD | Searches up to 5 moves ahead (time-limited to about 5 s per move; less when the clock is low) |

While the engine is thinking, the side panel shows `THINK`.

### 2) 2 Players
One shared screen. Choose the view: **ONE SIDE**, **TWO SIDES** (pieces and joystick directions flip on each turn), or **PIECES ONLY** (pieces face each player, joystick stays the same).

### 3) VS Phone (Wi-Fi)
1. Pick a timer on the ESP32. The board waits for the phone.
2. On your phone, connect to Wi-Fi **`Chess-ESP32`** (password **`1234567890`**).
3. Open **http://192.168.4.1** in the browser.
4. Choose your colour. Tap a piece to see its legal moves, then tap a destination. Pawn promotion shows a piece picker.

The ESP32 player uses the joystick; the phone plays the other colour. A saved Wi-Fi game resumes with the same colours after a reboot.

> The Wi-Fi access point is always on (in every mode). To change the name or password, edit `PHONE_AP_SSID` and `PHONE_AP_PASSWORD` near the top of the sketch. The password must be at least 8 characters.

---

## 🛠️ البرمجة | Programming

- Arduino IDE
- ESP32 Board Package
- **Adafruit GFX Library**
- **Adafruit ST7735 and ST7789 Library**
- *(Preferences, WiFi and WebServer are included with the ESP32 board package.)*

If the colours look wrong or the image is shifted, change `INITR_BLACKTAB` in `setup()` to `INITR_GREENTAB` or `INITR_REDTAB` to match your display.

### Upgrading from v1
v2.0 changes the save format, so a game saved by an older version is ignored once and a new game starts. Nothing else needs to change — the wiring is identical.

---

## 🔬 ملاحظات تقنية | Technical Notes

- The move generator was checked against the standard chess *perft* counts and cross-checked against the original rules code on 35,000+ positions.
- The new engine beat the old HARD AI 8–0 in test games, and the three levels are clearly ordered by strength (HARD > MEDIUM > EASY).
- Save data is about 3.3 KB (stored with `Preferences`).

---

## المطور | Developer

مشروع شخصي باستخدام ESP32.
