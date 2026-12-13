# ♟️ ESP32 Chess Game

**لعبة شطرنج باستخدام ESP32 وشاشة TFT وجويستيك**

مشروع لعبة شطرنج إلكترونية باستخدام لوحة ESP32، وشاشة TFT ملونة، وعصا تحكم (Joystick).

## المكونات | Components

- ESP32
- TFT Display (ST7735)
- Joystick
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

## طريقة العمل | How It Works

يتم التحكم في قطع الشطرنج باستخدام عصا التحكم، وتُعرض رقعة الشطرنج والقطع على شاشة TFT.

The chess pieces are controlled using the joystick, while the chessboard and pieces are displayed on the TFT screen.

## البرمجة | Programming

- Arduino IDE
- ESP32 Board Package
- Adafruit GFX Library
- Adafruit ST7735 Library

## المطور | Developer

مشروع شخصي باستخدام ESP32.
