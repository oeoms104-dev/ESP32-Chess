#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>

// ================= الشاشة =================
#define TFT_CS   17
#define TFT_DC   16
#define TFT_RST  21

Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);

// ================= الجويستيك =================
#define JOY_X 34
#define JOY_Y 35
#define JOY_SW 25

// ================= الرقعة =================
#define CELL 16
#define START_X 0
#define START_Y 0

#define WHITE_PLAYER  1
#define BLACK_PLAYER -1

struct Piece {
  int8_t type;
  int8_t color;
};

Piece board[8][8];

int cursorX = 4;
int cursorY = 6;
int selectedX = -1;
int selectedY = -1;
int turn = WHITE_PLAYER;

bool gameOver = false;

// ================= أوضاع اللعب =================
enum GameMode {
  MODE_COMPUTER,
  MODE_TWO_PLAYERS,
  MODE_PHONE
};

// ================= اللعب ضد الجوال عبر Wi-Fi =================
WebServer chessServer(80);
bool phoneServerStarted = false;
int phonePlayerColor = BLACK_PLAYER;
bool phoneColorChosen = false;
const char *PHONE_AP_SSID = "Chess-ESP32";
const char *PHONE_AP_PASSWORD = "1234567890";


GameMode gameMode = MODE_COMPUTER;
bool modeSelected = false;
int menuCursor = 0;

// ================= مستويات صعوبة الكمبيوتر =================
enum Difficulty {
  EASY,
  MEDIUM,
  HARD
};

Difficulty computerDifficulty = MEDIUM;
bool selectingDifficulty = false;
int difficultyCursor = 1;

// ================= إعداد لون اللاعب والمؤقت =================
enum BotColorChoice {
  BOT_WHITE,
  BOT_BLACK,
  RANDOM_BOT_COLOR
};

BotColorChoice botColorChoice = BOT_WHITE;
bool selectingColor = false;
int colorCursor = 0;

const unsigned long TIMER_OPTIONS[] = {
  0UL, 60000UL, 180000UL, 300000UL, 600000UL
};
const char *TIMER_NAMES[] = {
  "NO TIMER", "1 MIN", "3 MIN", "5 MIN", "10 MIN"
};
const int TIMER_OPTION_COUNT = 5;
int timerCursor = 3;
bool selectingTimer = false;

// خيارات اتجاه وضع لاعبين:
// 0 = جهة واحدة، 1 = جميع القطع تنقلب عند تبديل الدور، 2 = القطع فقط تتجه للاعبين
int twoPlayerView = 0;
int viewCursor = 0;
bool selectingView = false;

bool timerEnabled = false;
unsigned long initialTimeMs = 0;
unsigned long whiteTimeMs = 0;
unsigned long blackTimeMs = 0;
unsigned long lastClockUpdate = 0;
unsigned long lastClockDisplaySecond = 0xFFFFFFFFUL;
int humanColor = WHITE_PLAYER;
int computerColor = BLACK_PLAYER;

enum GameStatus {
  STATUS_PLAYING,
  STATUS_CHECK,
  STATUS_DRAW,
  STATUS_DRAW_KINGS,
  STATUS_WHITE_MATE,
  STATUS_BLACK_MATE,
  STATUS_WHITE_TIMEOUT,
  STATUS_BLACK_TIMEOUT
};

GameStatus gameStatus = STATUS_PLAYING;

// ================= سجل النقلات =================
const int MAX_MOVE_HISTORY = 120;
char moveHistory[MAX_MOVE_HISTORY][12];
int moveHistoryCount = 0;
int moveHistoryScroll = 0;
bool showingMoveLog = false;

// ================= الميزات الإضافية =================
Preferences chessPrefs;
const int MAX_REVIEW_STATES = 25; // الحالة الابتدائية وآخر 24 نقلة للمراجعة
Piece reviewStates[MAX_REVIEW_STATES][8][8];
int reviewStateCount = 0;
int reviewIndex = 0;
bool reviewingGame = false;
bool showingCaptured = false;
// إحداثيات آخر نقلة لتمييز مربعي البداية والنهاية.
int8_t lastMoveFromX = -1, lastMoveFromY = -1;
int8_t lastMoveToX = -1, lastMoveToY = -1;
Piece capturedWhite[16]; // القطع التي أكلها الأبيض
Piece capturedBlack[16]; // القطع التي أكلها الأسود
int capturedWhiteCount = 0;
int capturedBlackCount = 0;

struct SavedGame {
  uint32_t magic;
  Piece savedBoard[8][8];
  int8_t savedTurn;
  uint8_t savedGameMode;
  uint8_t savedDifficulty;
  uint8_t savedTwoPlayerView;
  int8_t savedHumanColor;
  int8_t savedComputerColor;
  uint8_t savedTimerEnabled;
  uint32_t savedInitialTime;
  uint32_t savedWhiteTime;
  uint32_t savedBlackTime;
  uint8_t savedGameOver;
  uint8_t savedGameStatus;
  uint8_t savedKingMoved[2];
  uint8_t savedRookMoved[2][2];
  int8_t savedEnPassantX, savedEnPassantY;
  uint16_t savedMoveCount;
  char savedMoves[MAX_MOVE_HISTORY][12];
  uint8_t savedWhiteCapturedCount, savedBlackCapturedCount;
  Piece savedWhiteCaptured[16], savedBlackCaptured[16];
  uint16_t savedReviewCount;
  // تخزين كل قطعة في بايت واحد لتبقى بيانات Preferences أقل من حد 4000 بايت.
  uint8_t savedReviewStates[MAX_REVIEW_STATES][64];
};
const uint32_t SAVE_MAGIC = 0x43485332UL;
// مخزن ثابت لتجنب وضع كتلة الحفظ الكبيرة على مكدس مهام ESP32.
static SavedGame savedGameBuffer;

void saveCurrentGame();
void loadSavedGame();
void saveReviewState();
void drawCapturedPieces();
void drawReviewBoard();
void startPhoneNetwork();
void sendPhoneGameState();

void recordMove(int x1, int y1, int x2, int y2) {
  char notation[12];
  snprintf(notation, sizeof(notation), "%c%d-%c%d",
           'a' + x1, 8 - y1, 'a' + x2, 8 - y2);

  if (moveHistoryCount < MAX_MOVE_HISTORY) {
    strncpy(moveHistory[moveHistoryCount], notation,
            sizeof(moveHistory[0]) - 1);
    moveHistory[moveHistoryCount][sizeof(moveHistory[0]) - 1] = '\0';
    moveHistoryCount++;
  } else {
    for (int i = 1; i < MAX_MOVE_HISTORY; i++) {
      strncpy(moveHistory[i - 1], moveHistory[i],
              sizeof(moveHistory[0]));
    }
    strncpy(moveHistory[MAX_MOVE_HISTORY - 1], notation,
            sizeof(moveHistory[0]) - 1);
    moveHistory[MAX_MOVE_HISTORY - 1][sizeof(moveHistory[0]) - 1] = '\0';
  }

  moveHistoryScroll = max(0, moveHistoryCount - 9);
}


unsigned long buttonPressStart = 0;
bool buttonWasPressed = false;
bool longPressHandled = false;

bool promotionPending = false;
int promotionX = -1;
int promotionY = -1;
int promotionChoice = 0;

bool kingMoved[2] = {false, false};
bool rookMoved[2][2] = {{false, false}, {false, false}};

int enPassantX = -1;
int enPassantY = -1;

unsigned long lastMove = 0;
unsigned long lastButton = 0;
bool oldButton = HIGH;

// ================= الألوان =================
const uint16_t LIGHT_SQUARE = 0xEF5D;
const uint16_t DARK_SQUARE  = 0x7D13;
const uint16_t WHITE_PIECE  = 0xFFFF;
const uint16_t BLACK_PIECE  = 0x18E3;
const uint16_t WHITE_EDGE   = 0x4208;
const uint16_t BLACK_EDGE   = 0xFFFF;
const uint16_t CURSOR_COLOR = 0xFFE0;
const uint16_t SELECT_COLOR = 0x07FF;
const uint16_t MOVE_DOT     = 0x2D6B;
const uint16_t CHECK_COLOR  = 0xF800;
const uint16_t PANEL_COLOR  = 0x2124;
const uint16_t TEXT_COLOR   = 0xFFFF;

void saveReviewState() {
  if (reviewStateCount >= MAX_REVIEW_STATES) {
    for (int i = 1; i < MAX_REVIEW_STATES; i++)
      memcpy(reviewStates[i - 1], reviewStates[i], sizeof(reviewStates[i]));
    reviewStateCount--;
  }
  memcpy(reviewStates[reviewStateCount], board, sizeof(board));
  reviewStateCount++;
  reviewIndex = reviewStateCount - 1;
}

void saveCurrentGame() {
  if (!modeSelected || reviewingGame) return;

  // استخدم مخزنًا ثابتًا بدل متغير محلي كبير قد يستهلك مكدس ESP32.
  SavedGame &data = savedGameBuffer;
  memset(&data, 0, sizeof(data));
  data.magic = SAVE_MAGIC;
  memcpy(data.savedBoard, board, sizeof(board));
  data.savedTurn = turn;
  data.savedGameMode = (uint8_t)gameMode;
  data.savedDifficulty = (uint8_t)computerDifficulty;
  data.savedTwoPlayerView = (uint8_t)twoPlayerView;
  data.savedHumanColor = humanColor;
  data.savedComputerColor = computerColor;
  data.savedTimerEnabled = timerEnabled;
  data.savedInitialTime = initialTimeMs;
  data.savedWhiteTime = whiteTimeMs;
  data.savedBlackTime = blackTimeMs;
  data.savedGameOver = gameOver;
  data.savedGameStatus = (uint8_t)gameStatus;
  memcpy(data.savedKingMoved, kingMoved, sizeof(kingMoved));
  memcpy(data.savedRookMoved, rookMoved, sizeof(rookMoved));
  data.savedEnPassantX = enPassantX;
  data.savedEnPassantY = enPassantY;
  data.savedMoveCount = moveHistoryCount;
  memcpy(data.savedMoves, moveHistory, sizeof(moveHistory));
  data.savedWhiteCapturedCount = capturedWhiteCount;
  data.savedBlackCapturedCount = capturedBlackCount;
  memcpy(data.savedWhiteCaptured, capturedWhite, sizeof(capturedWhite));
  memcpy(data.savedBlackCaptured, capturedBlack, sizeof(capturedBlack));
  data.savedReviewCount = reviewStateCount;
  for (int r = 0; r < reviewStateCount; r++) {
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 8; x++) {
        Piece p = reviewStates[r][y][x];
        data.savedReviewStates[r][y * 8 + x] =
            (uint8_t)(p.type & 0x07) | (p.color == BLACK_PLAYER ? 0x08 : 0x00);
      }
    }
  }

  if (!chessPrefs.begin("esp-chess", false)) {
    Serial.println("SAVE ERROR: Preferences begin failed");
    return;
  }
  size_t written = chessPrefs.putBytes("game", &data, sizeof(data));
  chessPrefs.end();

  if (written == sizeof(data)) {
    Serial.printf("SAVE OK: %u bytes\n", (unsigned int)written);
  } else {
    Serial.printf("SAVE ERROR: wrote %u of %u bytes\n",
                  (unsigned int)written, (unsigned int)sizeof(data));
  }
}

void loadSavedGame() {
  SavedGame &data = savedGameBuffer;

  if (!chessPrefs.begin("esp-chess", true)) {
    Serial.println("LOAD ERROR: Preferences begin failed");
    return;
  }

  size_t size = chessPrefs.getBytesLength("game");
  size_t read = 0;
  if (size == sizeof(data))
    read = chessPrefs.getBytes("game", &data, sizeof(data));
  chessPrefs.end();

  bool valid = size == sizeof(data) &&
               read == sizeof(data) &&
               data.magic == SAVE_MAGIC &&
               (data.savedTurn == WHITE_PLAYER || data.savedTurn == BLACK_PLAYER);

  // تحقق إضافي من القيم الأساسية قبل اعتماد البيانات المحفوظة.
  valid = valid && data.savedGameMode <= MODE_PHONE &&
          data.savedDifficulty <= HARD &&
          data.savedWhiteCapturedCount <= 16 &&
          data.savedBlackCapturedCount <= 16 &&
          data.savedMoveCount <= MAX_MOVE_HISTORY &&
          data.savedReviewCount <= MAX_REVIEW_STATES;

  if (!valid) {
    Serial.printf("NO VALID SAVED GAME (stored=%u expected=%u read=%u)\n",
                  (unsigned int)size, (unsigned int)sizeof(data),
                  (unsigned int)read);
    return;
  }

  memcpy(board, data.savedBoard, sizeof(board));
  turn = data.savedTurn;
  gameMode = (GameMode)data.savedGameMode;
  computerDifficulty = (Difficulty)data.savedDifficulty;
  twoPlayerView = data.savedTwoPlayerView;
  humanColor = data.savedHumanColor;
  computerColor = data.savedComputerColor;
  timerEnabled = data.savedTimerEnabled;
  initialTimeMs = data.savedInitialTime;
  whiteTimeMs = data.savedWhiteTime;
  blackTimeMs = data.savedBlackTime;
  gameOver = data.savedGameOver;
  gameStatus = (GameStatus)data.savedGameStatus;
  memcpy(kingMoved, data.savedKingMoved, sizeof(kingMoved));
  memcpy(rookMoved, data.savedRookMoved, sizeof(rookMoved));
  enPassantX = data.savedEnPassantX;
  enPassantY = data.savedEnPassantY;
  moveHistoryCount = data.savedMoveCount;
  memcpy(moveHistory, data.savedMoves, sizeof(moveHistory));
  capturedWhiteCount = data.savedWhiteCapturedCount;
  capturedBlackCount = data.savedBlackCapturedCount;
  memcpy(capturedWhite, data.savedWhiteCaptured, sizeof(capturedWhite));
  memcpy(capturedBlack, data.savedBlackCaptured, sizeof(capturedBlack));
  reviewStateCount = data.savedReviewCount;
  // استعادة آخر نقلة من سجل النقلات دون تغيير حجم بيانات الحفظ.
  lastMoveFromX = lastMoveFromY = -1;
  lastMoveToX = lastMoveToY = -1;
  if (moveHistoryCount > 0) {
    char fromFile = 0, toFile = 0;
    int fromRank = 0, toRank = 0;
    if (sscanf(moveHistory[moveHistoryCount - 1], "%c%d-%c%d",
               &fromFile, &fromRank, &toFile, &toRank) == 4 &&
        fromFile >= 'a' && fromFile <= 'h' &&
        toFile >= 'a' && toFile <= 'h' &&
        fromRank >= 1 && fromRank <= 8 &&
        toRank >= 1 && toRank <= 8) {
      lastMoveFromX = fromFile - 'a';
      lastMoveFromY = 8 - fromRank;
      lastMoveToX = toFile - 'a';
      lastMoveToY = 8 - toRank;
    }
  }
  for (int r = 0; r < reviewStateCount; r++) {
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 8; x++) {
        uint8_t packed = data.savedReviewStates[r][y * 8 + x];
        reviewStates[r][y][x].type = packed & 0x07;
        reviewStates[r][y][x].color = (packed & 0x08) ? BLACK_PLAYER : WHITE_PLAYER;
      }
    }
  }

  modeSelected = true;
  showingMoveLog = false;
  reviewingGame = false;
  showingCaptured = false;
  selectedX = selectedY = -1;
  cursorX = 4;
  cursorY = (gameMode == MODE_COMPUTER && humanColor == BLACK_PLAYER) ? 1 : 6;
  lastClockUpdate = millis();
  lastClockDisplaySecond = 0xFFFFFFFFUL;
  Serial.println("LOAD OK: saved game restored");
}

void drawCapturedPieces() {
  tft.fillScreen(PANEL_COLOR);
  tft.setTextSize(1);
  tft.setTextColor(0xFFE0);
  tft.setCursor(8, 5); tft.print("CAPTURED PIECES");
  tft.drawFastHLine(5, 17, 150, 0x7BEF);
  tft.setTextColor(WHITE_PIECE); tft.setCursor(8, 27); tft.print("WHITE TOOK:");
  for (int i = 0; i < capturedWhiteCount; i++) drawMiniPieceIcon(capturedWhite[i].type, 12 + (i % 7) * 20, 48 + (i / 7) * 22, capturedWhite[i].color == WHITE_PLAYER ? WHITE_PIECE : BLACK_PIECE);
  tft.setTextColor(0xFFE0); tft.setCursor(8, 83); tft.print("BLACK TOOK:");
  for (int i = 0; i < capturedBlackCount; i++) drawMiniPieceIcon(capturedBlack[i].type, 12 + (i % 7) * 20, 103 + (i / 7) * 18, capturedBlack[i].color == WHITE_PLAYER ? WHITE_PIECE : BLACK_PIECE);
  tft.setTextColor(TEXT_COLOR); tft.setCursor(8, 121); tft.print("PRESS: NEXT");
}

void drawReviewBoard() {
  if (reviewStateCount <= 0) return;
  Piece liveBoard[8][8];
  memcpy(liveBoard, board, sizeof(board));
  memcpy(board, reviewStates[reviewIndex], sizeof(board));
  drawBoard();
  memcpy(board, liveBoard, sizeof(board));
  tft.fillRect(128, 0, 32, 128, PANEL_COLOR);
  tft.setTextSize(1); tft.setTextColor(0xFFE0); tft.setCursor(130, 8); tft.print("REVIEW");
  tft.setTextColor(TEXT_COLOR); tft.setCursor(130, 35); tft.print(reviewIndex == 0 ? "START" : "MOVE");
  tft.setCursor(130, 48); tft.print(reviewIndex);
  tft.setCursor(130, 105); tft.print("PRESS");
}

void drawMoveLog() {
  tft.fillScreen(PANEL_COLOR);
  tft.setTextSize(1);
  tft.setTextColor(0xFFE0);
  tft.setCursor(8, 5);
  tft.print("MOVE HISTORY");
  tft.drawFastHLine(5, 17, 150, 0x7BEF);

  if (moveHistoryCount == 0) {
    tft.setTextColor(TEXT_COLOR);
    tft.setCursor(8, 48);
    tft.print("NO MOVES YET");
  } else {
    int visibleCount = min(9, moveHistoryCount);
    int first = constrain(moveHistoryScroll, 0,
                          max(0, moveHistoryCount - visibleCount));

    for (int row = 0; row < visibleCount; row++) {
      int index = first + row;
      int y = 23 + row * 11;
      tft.setTextColor((index % 2 == 0) ? WHITE_PIECE : 0xFFE0);
      tft.setCursor(8, y);
      tft.print(index + 1);
      tft.print(index % 2 == 0 ? ". W " : ". B ");
      tft.print(moveHistory[index]);
    }
  }

  tft.drawFastHLine(5, 119, 150, 0x7BEF);
  tft.setTextColor(TEXT_COLOR);
  tft.setCursor(8, 122);
  tft.print("PRESS: BACK");
}


// ================= أدوات أساسية =================
int colorIndex(int color) {
  return color == WHITE_PLAYER ? 0 : 1;
}

void setPiece(int x, int y, int type, int color) {
  board[y][x] = {(int8_t)type, (int8_t)color};
}

void setupBoard() {
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++)
      board[y][x] = {0, 0};

  int back[8] = {4, 2, 3, 5, 6, 3, 2, 4};

  for (int x = 0; x < 8; x++) {
    setPiece(x, 0, back[x], BLACK_PLAYER);
    setPiece(x, 1, 1, BLACK_PLAYER);
    setPiece(x, 6, 1, WHITE_PLAYER);
    setPiece(x, 7, back[x], WHITE_PLAYER);
  }
}

// ================= اتجاه الرقعة حسب جهة اللاعب =================
bool boardFlipped() {
  // في وضع الكمبيوتر تنقلب الرقعة إذا كان اللاعب البشري أسود.
  // في وضع لاعبين، خيار TWO SIDES لا يقلب الرقعة؛ بل يقلب القطع فقط.
  if (gameMode == MODE_COMPUTER)
    return humanColor == BLACK_PLAYER;
  // في وضع الجوال تكون جهة اللاعب الذي اختاره في أسفل الرقعة.
  if (gameMode == MODE_PHONE)
    return phonePlayerColor == WHITE_PLAYER;

  return false;
}

bool piecesFaceBlackSide() {
  return gameMode == MODE_TWO_PLAYERS && twoPlayerView == 2;
}

int displayX(int boardX) {
  return boardFlipped() ? 7 - boardX : boardX;
}

int displayY(int boardY) {
  return boardFlipped() ? 7 - boardY : boardY;
}

// ================= رسم المربعات =================
void drawSquare(int x, int y) {
  int sx = displayX(x);
  int sy = displayY(y);

  int px = START_X + sx * CELL;
  int py = START_Y + sy * CELL;

  uint16_t color =
    ((x + y) % 2 == 0) ? LIGHT_SQUARE : DARK_SQUARE;

  tft.fillRect(px, py, CELL, CELL, color);
}

// أدوات رسم قطعة مع تدوير شكلها 180 درجة حول مركزها عند الحاجة.
bool rotateCurrentPiece = false;
int pieceCenterX = 0, pieceCenterY = 0;
int pieceTX(int x) { return rotateCurrentPiece ? 2 * pieceCenterX - x : x; }
int pieceTY(int y) { return rotateCurrentPiece ? 2 * pieceCenterY - y : y; }
void pPixel(int x,int y,uint16_t c){ tft.drawPixel(pieceTX(x),pieceTY(y),c); }
void pLine(int x1,int y1,int x2,int y2,uint16_t c){ tft.drawLine(pieceTX(x1),pieceTY(y1),pieceTX(x2),pieceTY(y2),c); }
void pHLine(int x,int y,int w,uint16_t c){ if(rotateCurrentPiece) tft.drawFastHLine(pieceCenterX-(x+w-1-pieceCenterX),pieceTY(y),w,c); else tft.drawFastHLine(x,y,w,c); }
void pVLine(int x,int y,int h,uint16_t c){ if(rotateCurrentPiece) tft.drawFastVLine(pieceTX(x),pieceCenterY-(y+h-1-pieceCenterY),h,c); else tft.drawFastVLine(x,y,h,c); }
void pRect(int x,int y,int w,int h,uint16_t c){ if(rotateCurrentPiece) tft.drawRect(pieceCenterX-(x+w-1-pieceCenterX),pieceCenterY-(y+h-1-pieceCenterY),w,h,c); else tft.drawRect(x,y,w,h,c); }
void pFillRect(int x,int y,int w,int h,uint16_t c){ if(rotateCurrentPiece) tft.fillRect(pieceCenterX-(x+w-1-pieceCenterX),pieceCenterY-(y+h-1-pieceCenterY),w,h,c); else tft.fillRect(x,y,w,h,c); }
void pRoundRect(int x,int y,int w,int h,int r,uint16_t c){ if(rotateCurrentPiece) tft.drawRoundRect(pieceCenterX-(x+w-pieceCenterX),pieceCenterY-(y+h-pieceCenterY),w,h,r,c); else tft.drawRoundRect(x,y,w,h,r,c); }
void pFillRoundRect(int x,int y,int w,int h,int r,uint16_t c){ if(rotateCurrentPiece) tft.fillRoundRect(pieceCenterX-(x+w-pieceCenterX),pieceCenterY-(y+h-pieceCenterY),w,h,r,c); else tft.fillRoundRect(x,y,w,h,r,c); }
void pCircle(int x,int y,int r,uint16_t c){ tft.drawCircle(pieceTX(x),pieceTY(y),r,c); }
void pFillCircle(int x,int y,int r,uint16_t c){ tft.fillCircle(pieceTX(x),pieceTY(y),r,c); }
void pTriangle(int x1,int y1,int x2,int y2,int x3,int y3,uint16_t c){ tft.drawTriangle(pieceTX(x1),pieceTY(y1),pieceTX(x2),pieceTY(y2),pieceTX(x3),pieceTY(y3),c); }
void pFillTriangle(int x1,int y1,int x2,int y2,int x3,int y3,uint16_t c){ tft.fillTriangle(pieceTX(x1),pieceTY(y1),pieceTX(x2),pieceTY(y2),pieceTX(x3),pieceTY(y3),c); }

// ================= رسم القطع =================
void drawPiece(int x, int y) {
  Piece p = board[y][x];
  if (p.type == 0) return;

  int cx = displayX(x) * CELL + 8;
  int cy = displayY(y) * CELL + 8;

  bool isWhite = (p.color == WHITE_PLAYER);
  pieceCenterX = cx;
  pieceCenterY = cy;
  // TWO SIDES: كل القطع تواجه الاتجاه نفسه، وتنقلب كلها 180 درجة
  // عندما يصبح الدور للأسود، ثم تعود عند رجوع الدور للأبيض.
  // PIECES ONLY: القطع السوداء تواجه الجهة المقابلة دائمًا.
  rotateCurrentPiece =
    (gameMode == MODE_TWO_PLAYERS && twoPlayerView == 1 &&
     turn == BLACK_PLAYER) ||
    (piecesFaceBlackSide() && p.color == BLACK_PLAYER);

  uint16_t fillColor = isWhite ? WHITE_PIECE : BLACK_PIECE;
  uint16_t edgeColor = isWhite ? WHITE_EDGE : BLACK_EDGE;

  pFillRoundRect(cx - 6, cy + 4, 12, 3, 1, fillColor);
  pRoundRect(cx - 6, cy + 4, 12, 3, 1, edgeColor);

  switch (p.type) {
    case 1:
      pFillCircle(cx, cy - 3, 3, fillColor);
      pCircle(cx, cy - 3, 3, edgeColor);

      pFillTriangle(cx - 5, cy + 4, cx + 5, cy + 4,
                       cx, cy - 1, fillColor);

      pLine(cx - 5, cy + 4, cx, cy - 1, edgeColor);
      pLine(cx + 5, cy + 4, cx, cy - 1, edgeColor);
      pHLine(cx - 4, cy + 2, 8, edgeColor);
      break;

    case 2:
      pFillTriangle(cx - 5, cy + 4, cx + 5, cy + 4,
                       cx + 3, cy - 1, fillColor);

      pFillTriangle(cx - 3, cy + 1, cx - 2, cy - 5,
                       cx + 4, cy - 3, fillColor);

      pFillTriangle(cx - 2, cy - 5, cx + 1, cy - 7,
                       cx + 2, cy - 2, fillColor);

      pLine(cx - 3, cy + 1, cx - 2, cy - 5, edgeColor);
      pLine(cx - 2, cy - 5, cx + 4, cy - 3, edgeColor);
      pLine(cx + 4, cy - 3, cx + 5, cy + 4, edgeColor);
      pPixel(cx + 2, cy - 3, edgeColor);
      pLine(cx - 4, cy + 2, cx + 3, cy + 2, edgeColor);
      break;

    case 3:
      pFillRoundRect(cx - 4, cy - 1, 8, 6, 2, fillColor);
      pRoundRect(cx - 4, cy - 1, 8, 6, 2, edgeColor);

      pFillRoundRect(cx - 2, cy - 5, 4, 5, 1, fillColor);
      pRoundRect(cx - 2, cy - 5, 4, 5, 1, edgeColor);

      pFillCircle(cx, cy - 5, 3, fillColor);
      pCircle(cx, cy - 5, 3, edgeColor);

      pLine(cx - 1, cy - 7, cx + 1, cy - 3, edgeColor);
      pHLine(cx - 5, cy + 5, 10, edgeColor);
      break;

    case 4:
      pFillRect(cx - 5, cy - 2, 10, 7, fillColor);
      pRect(cx - 5, cy - 2, 10, 7, edgeColor);

      pFillRect(cx - 5, cy - 6, 3, 4, fillColor);
      pFillRect(cx - 1, cy - 6, 3, 4, fillColor);
      pFillRect(cx + 3, cy - 6, 3, 4, fillColor);

      pRect(cx - 5, cy - 6, 3, 4, edgeColor);
      pRect(cx - 1, cy - 6, 3, 4, edgeColor);
      pRect(cx + 3, cy - 6, 3, 4, edgeColor);
      break;

    case 5:
      pFillTriangle(cx - 5, cy + 3, cx + 5, cy + 3,
                       cx, cy - 2, fillColor);

      pLine(cx - 5, cy + 3, cx, cy - 2, edgeColor);
      pLine(cx, cy - 2, cx + 5, cy + 3, edgeColor);

      pFillCircle(cx - 5, cy - 2, 2, fillColor);
      pFillCircle(cx, cy - 6, 2, fillColor);
      pFillCircle(cx + 5, cy - 2, 2, fillColor);

      pCircle(cx - 5, cy - 2, 2, edgeColor);
      pCircle(cx, cy - 6, 2, edgeColor);
      pCircle(cx + 5, cy - 2, 2, edgeColor);

      pHLine(cx - 5, cy + 3, 10, edgeColor);
      break;

    case 6:
      pFillRoundRect(cx - 4, cy - 2, 8, 7, 1, fillColor);
      pRoundRect(cx - 4, cy - 2, 8, 7, 1, edgeColor);

      pVLine(cx, cy - 9, 8, edgeColor);
      pHLine(cx - 3, cy - 7, 7, edgeColor);
      pPixel(cx, cy - 9, fillColor);
      break;
  }
  rotateCurrentPiece = false;
}

// ================= أيقونات الترقية =================
void drawMiniPieceIcon(int type, int cx, int cy, uint16_t color) {
  uint16_t edge =
    (color == WHITE_PIECE) ? WHITE_EDGE : BLACK_EDGE;

  if (type == 5) {
    tft.fillTriangle(cx - 5, cy + 4, cx + 5, cy + 4,
                     cx, cy - 2, color);

    tft.fillCircle(cx - 5, cy - 2, 2, color);
    tft.fillCircle(cx, cy - 6, 2, color);
    tft.fillCircle(cx + 5, cy - 2, 2, color);

    tft.drawFastHLine(cx - 5, cy + 4, 11, edge);

  } else if (type == 4) {
    tft.fillRect(cx - 5, cy - 2, 10, 8, color);

    tft.fillRect(cx - 5, cy - 6, 3, 4, color);
    tft.fillRect(cx - 1, cy - 6, 3, 4, color);
    tft.fillRect(cx + 3, cy - 6, 3, 4, color);

    tft.drawRect(cx - 5, cy - 2, 10, 8, edge);

  } else if (type == 3) {
    tft.fillRoundRect(cx - 4, cy - 1, 8, 7, 2, color);
    tft.drawRoundRect(cx - 4, cy - 1, 8, 7, 2, edge);

    tft.fillRoundRect(cx - 2, cy - 5, 4, 5, 1, color);
    tft.drawRoundRect(cx - 2, cy - 5, 4, 5, 1, edge);

    tft.fillCircle(cx, cy - 5, 3, color);
    tft.drawCircle(cx, cy - 5, 3, edge);

    tft.drawLine(cx - 1, cy - 7, cx + 1, cy - 3, edge);

  } else if (type == 2) {
    tft.fillTriangle(cx - 5, cy + 5, cx + 5, cy + 5,
                     cx + 3, cy - 5, color);

    tft.fillTriangle(cx - 3, cy + 1, cx - 2, cy - 6,
                     cx + 4, cy - 3, color);

    tft.drawPixel(cx + 2, cy - 3, edge);
  }

  tft.drawFastHLine(cx - 6, cy + 7, 13, edge);
}

// ================= فحص الرقعة =================
bool inside(int x, int y) {
  return x >= 0 && x < 8 && y >= 0 && y < 8;
}

bool clearPath(int x1, int y1, int x2, int y2) {
  int dx = (x2 > x1) - (x2 < x1);
  int dy = (y2 > y1) - (y2 < y1);

  int x = x1 + dx;
  int y = y1 + dy;

  while (x != x2 || y != y2) {
    if (board[y][x].type != 0) return false;

    x += dx;
    y += dy;
  }

  return true;
}

// ================= حركة القطع =================
bool basicMove(int x1, int y1, int x2, int y2) {
  if (!inside(x1, y1) || !inside(x2, y2)) return false;

  Piece p = board[y1][x1];
  Piece target = board[y2][x2];

  if (p.type == 0 ||
      (target.type != 0 && target.color == p.color))
    return false;

  int dx = x2 - x1;
  int dy = y2 - y1;

  int ax = abs(dx);
  int ay = abs(dy);

  switch (p.type) {
    case 1: {
      int direction =
        (p.color == WHITE_PLAYER) ? -1 : 1;

      int startRow =
        (p.color == WHITE_PLAYER) ? 6 : 1;

      if (dx == 0 && dy == direction &&
          target.type == 0)
        return true;

      if (dx == 0 && dy == 2 * direction &&
          y1 == startRow &&
          target.type == 0 &&
          board[y1 + direction][x1].type == 0)
        return true;

      if (ax == 1 && dy == direction &&
          target.type != 0 &&
          target.color != p.color)
        return true;

      if (ax == 1 && dy == direction &&
          target.type == 0 &&
          x2 == enPassantX &&
          y2 == enPassantY)
        return true;

      return false;
    }

    case 2:
      return (ax == 2 && ay == 1) ||
             (ax == 1 && ay == 2);

    case 3:
      return ax == ay && clearPath(x1, y1, x2, y2);

    case 4:
      return (dx == 0 || dy == 0) &&
             clearPath(x1, y1, x2, y2);

    case 5:
      return (ax == ay || dx == 0 || dy == 0) &&
             clearPath(x1, y1, x2, y2);

    case 6:
      return ax <= 1 && ay <= 1 && (ax + ay > 0);
  }

  return false;
}

// ================= إيجاد الملك والهجوم =================
bool findKing(int color, int &kx, int &ky) {
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++)
      if (board[y][x].type == 6 &&
          board[y][x].color == color) {
        kx = x;
        ky = y;
        return true;
      }

  return false;
}

bool isAttacked(int x, int y, int byColor) {
  for (int py = 0; py < 8; py++) {
    for (int px = 0; px < 8; px++) {
      Piece p = board[py][px];

      if (p.type == 0 || p.color != byColor)
        continue;

      if (p.type == 1) {
        int direction =
          (p.color == WHITE_PLAYER) ? -1 : 1;

        if (abs(px - x) == 1 &&
            y - py == direction)
          return true;

      } else if (p.type == 6) {
        if (max(abs(px - x), abs(py - y)) == 1)
          return true;

      } else if (basicMove(px, py, x, y)) {
        return true;
      }
    }
  }

  return false;
}

bool inCheck(int color) {
  int kx, ky;

  if (!findKing(color, kx, ky))
    return true;

  return isAttacked(kx, ky, -color);
}

// ================= التبييت =================
bool canCastle(int x1, int y1, int x2, int y2) {
  Piece king = board[y1][x1];

  if (king.type != 6 ||
      kingMoved[colorIndex(king.color)])
    return false;

  if (y1 != y2 || abs(x2 - x1) != 2)
    return false;

  if (inCheck(king.color))
    return false;

  int ci = colorIndex(king.color);

  int row =
    (king.color == WHITE_PLAYER) ? 7 : 0;

  if (y1 != row || x1 != 4)
    return false;

  bool rightSide = (x2 > x1);

  int rookX = rightSide ? 7 : 0;
  int rookSide = rightSide ? 1 : 0;

  if (rookMoved[ci][rookSide])
    return false;

  if (board[row][rookX].type != 4 ||
      board[row][rookX].color != king.color)
    return false;

  if (rightSide) {
    if (board[row][5].type != 0 ||
        board[row][6].type != 0)
      return false;

    if (isAttacked(5, row, -king.color) ||
        isAttacked(6, row, -king.color))
      return false;

  } else {
    if (board[row][1].type != 0 ||
        board[row][2].type != 0 ||
        board[row][3].type != 0)
      return false;

    if (isAttacked(3, row, -king.color) ||
        isAttacked(2, row, -king.color))
      return false;
  }

  return true;
}

// ================= النقلة القانونية =================
bool legalMove(int x1, int y1, int x2, int y2) {
  if (!inside(x1, y1) || !inside(x2, y2))
    return false;

  Piece moving = board[y1][x1];
  Piece target = board[y2][x2];

  if (moving.type == 0 || target.type == 6)
    return false;

  bool castle =
    moving.type == 6 && abs(x2 - x1) == 2;

  if (castle)
    return canCastle(x1, y1, x2, y2);

  if (!basicMove(x1, y1, x2, y2))
    return false;

  bool enPassant =
    moving.type == 1 &&
    x2 == enPassantX &&
    y2 == enPassantY &&
    target.type == 0 &&
    x1 != x2;

  board[y2][x2] = moving;
  board[y1][x1] = {0, 0};

  Piece capturedPawn = {0, 0};
  int capturedY = y2;

  if (enPassant) {
    capturedY =
      y2 + ((moving.color == WHITE_PLAYER) ? 1 : -1);

    capturedPawn = board[capturedY][x2];
    board[capturedY][x2] = {0, 0};
  }

  bool safe = !inCheck(moving.color);

  board[y1][x1] = moving;
  board[y2][x2] = target;

  if (enPassant)
    board[capturedY][x2] = capturedPawn;

  return safe;
}

// ================= التعادل =================
bool onlyKingsRemain() {
  int kings = 0;

  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      Piece p = board[y][x];

      if (p.type == 6) {
        kings++;
      } else if (p.type != 0) {
        return false;
      }
    }
  }

  return kings == 2;
}

bool hasLegalMove(int color) {
  for (int y1 = 0; y1 < 8; y1++)
    for (int x1 = 0; x1 < 8; x1++) {
      if (board[y1][x1].type == 0 ||
          board[y1][x1].color != color)
        continue;

      for (int y2 = 0; y2 < 8; y2++)
        for (int x2 = 0; x2 < 8; x2++)
          if (legalMove(x1, y1, x2, y2))
            return true;
    }

  return false;
}

// ================= حقوق التبييت =================
void updateCastleRights(int x1, int y1, Piece moving,
                        int x2, int y2, Piece captured) {
  int ci = colorIndex(moving.color);

  int homeRow =
    (moving.color == WHITE_PLAYER) ? 7 : 0;

  if (moving.type == 6)
    kingMoved[ci] = true;

  if (moving.type == 4 && y1 == homeRow) {
    if (x1 == 0) rookMoved[ci][0] = true;
    if (x1 == 7) rookMoved[ci][1] = true;
  }

  if (captured.type == 4) {
    int capturedColor = colorIndex(captured.color);

    int capturedHome =
      (captured.color == WHITE_PLAYER) ? 7 : 0;

    if (y2 == capturedHome && x2 == 0)
      rookMoved[capturedColor][0] = true;

    if (y2 == capturedHome && x2 == 7)
      rookMoved[capturedColor][1] = true;
  }
}

// ================= نهاية الدور =================
void finishTurn() {
  turn = -turn;
  if (gameMode == MODE_PHONE) {
    cursorX = 4;
    cursorY = (turn == BLACK_PLAYER) ? 1 : 6;
    selectedX = selectedY = -1;
  }
  lastClockUpdate = millis();

  bool check = inCheck(turn);
  bool moves = hasLegalMove(turn);

  gameStatus = STATUS_PLAYING;

  Serial.println();

  if (onlyKingsRemain()) {
    gameOver = true;
    gameStatus = STATUS_DRAW_KINGS;
    Serial.println("DRAW - ONLY TWO KINGS REMAIN!");

  } else if (check && !moves) {
    gameOver = true;

    gameStatus =
      (turn == WHITE_PLAYER)
      ? STATUS_BLACK_MATE
      : STATUS_WHITE_MATE;

    Serial.println("CHECKMATE!");
    Serial.println(
      turn == WHITE_PLAYER ? "BLACK WINS" : "WHITE WINS"
    );

  } else if (!check && !moves) {
    gameOver = true;
    gameStatus = STATUS_DRAW;
    Serial.println("DRAW - STALEMATE!");

  } else if (check) {
    gameStatus = STATUS_CHECK;
    Serial.println("CHECK!");
  }

  Serial.println(
    turn == WHITE_PLAYER ? "WHITE TURN" : "BLACK TURN"
  );
}

// ================= تنفيذ النقلة =================
void executeMove(int x1, int y1, int x2, int y2) {
  Piece moving = board[y1][x1];
  Piece captured = board[y2][x2];

  bool isEnPassant =
    moving.type == 1 &&
    x2 == enPassantX &&
    y2 == enPassantY &&
    captured.type == 0 &&
    x1 != x2;

  bool isCastle =
    moving.type == 6 && abs(x2 - x1) == 2;

  updateCastleRights(
    x1, y1, moving, x2, y2, captured
  );

  if (isEnPassant) {
    int pawnY = y2 + ((moving.color == WHITE_PLAYER) ? 1 : -1);
    captured = board[pawnY][x2];
    board[pawnY][x2] = {0, 0};
  }

  if (captured.type != 0) {
    if (moving.color == WHITE_PLAYER && capturedWhiteCount < 16)
      capturedWhite[capturedWhiteCount++] = captured;
    else if (moving.color == BLACK_PLAYER && capturedBlackCount < 16)
      capturedBlack[capturedBlackCount++] = captured;
  }

  board[y2][x2] = moving;
  board[y1][x1] = {0, 0};

  // حفظ إحداثيات آخر نقلة حتى تظهر باللون المميز على الرقعة.
  lastMoveFromX = x1;
  lastMoveFromY = y1;
  lastMoveToX = x2;
  lastMoveToY = y2;

  if (isCastle) {
    if (x2 == 6) {
      board[y2][5] = board[y2][7];
      board[y2][7] = {0, 0};
    } else {
      board[y2][3] = board[y2][0];
      board[y2][0] = {0, 0};
    }
  }

  enPassantX = -1;
  enPassantY = -1;

  if (moving.type == 1 && abs(y2 - y1) == 2) {
    enPassantX = x1;
    enPassantY = (y1 + y2) / 2;
  }

  selectedX = -1;
  selectedY = -1;

  // تسجيل النقلة بعد تنفيذها، سواء كانت للاعب أو للكمبيوتر.
  recordMove(x1, y1, x2, y2);

  if (moving.type == 1 &&
      ((moving.color == WHITE_PLAYER && y2 == 0) ||
       (moving.color == BLACK_PLAYER && y2 == 7))) {

    promotionPending = true;
    promotionX = x2;
    promotionY = y2;
    promotionChoice = 0;

    return;
  }

  finishTurn();
  saveReviewState();
  saveCurrentGame();
}

// ================= الترقية =================
void completePromotion() {
  const int choices[4] = {5, 4, 3, 2};

  board[promotionY][promotionX].type =
    choices[promotionChoice];

  // إضافة نوع القطعة التي تمت الترقية إليها في آخر نقلة.
  if (moveHistoryCount > 0) {
    const char promotionLetters[4] = {'Q', 'R', 'B', 'N'};
    size_t used = strlen(moveHistory[moveHistoryCount - 1]);
    if (used + 2 < sizeof(moveHistory[0])) {
      moveHistory[moveHistoryCount - 1][used] = '=';
      moveHistory[moveHistoryCount - 1][used + 1] =
        promotionLetters[promotionChoice];
      moveHistory[moveHistoryCount - 1][used + 2] = '\0';
    }
  }

  promotionPending = false;
  promotionX = -1;
  promotionY = -1;

  finishTurn();
  saveReviewState();
  saveCurrentGame();
}

// ================= لوحة الحالة =================
void panelText(int y, const char *line,
               uint16_t color = TEXT_COLOR) {
  tft.setTextSize(1);
  tft.setTextColor(color);
  tft.setCursor(130, y);
  tft.print(line);
}

void drawPanel() {
  tft.fillRect(128, 0, 32, 128, PANEL_COLOR);

  panelText(5, "CHESS", 0xFFE0);
  tft.drawFastHLine(130, 17, 28, 0x7BEF);

  panelText(25, "TURN");

  panelText(
    37,
    turn == WHITE_PLAYER ? "WHITE" : "BLACK",
    turn == WHITE_PLAYER ? WHITE_PIECE : 0xFFE0
  );

  tft.drawFastHLine(130, 53, 28, 0x7BEF);

  if (timerEnabled && !gameOver) {
    unsigned long whiteSeconds = (whiteTimeMs + 999UL) / 1000UL;
    unsigned long blackSeconds = (blackTimeMs + 999UL) / 1000UL;
    char whiteClockText[8];
    char blackClockText[8];
    snprintf(whiteClockText, sizeof(whiteClockText), "%02u:%02u",
             (unsigned int)(whiteSeconds / 60UL),
             (unsigned int)(whiteSeconds % 60UL));
    snprintf(blackClockText, sizeof(blackClockText), "%02u:%02u",
             (unsigned int)(blackSeconds / 60UL),
             (unsigned int)(blackSeconds % 60UL));
    panelText(55, whiteClockText, WHITE_PIECE);
    panelText(66, blackClockText, 0xFFE0);
  }

  if (gameStatus == STATUS_CHECK) {
    panelText(timerEnabled && !gameOver ? 82 : 63, "CHECK", CHECK_COLOR);

  } else if (gameStatus == STATUS_DRAW) {
    panelText(59, "DRAW", 0xFFE0);
    panelText(72, "STALE", 0xFFE0);
    panelText(84, "MATE", 0xFFE0);

  } else if (gameStatus == STATUS_DRAW_KINGS) {
    panelText(59, "DRAW", 0xFFE0);
    panelText(73, "KING", 0xFFE0);
    panelText(85, "VS", 0xFFE0);
    panelText(97, "KING", 0xFFE0);

  } else if (gameStatus == STATUS_WHITE_MATE) {
    panelText(59, "CHECK", CHECK_COLOR);
    panelText(72, "MATE", CHECK_COLOR);
    panelText(91, "WHITE", WHITE_PIECE);
    panelText(103, "WINS", 0xFFE0);

  } else if (gameStatus == STATUS_BLACK_MATE) {
    panelText(59, "CHECK", CHECK_COLOR);
    panelText(72, "MATE", CHECK_COLOR);
    panelText(91, "BLACK", WHITE_PIECE);
    panelText(103, "WINS", 0xFFE0);

  } else if (gameStatus == STATUS_WHITE_TIMEOUT) {
    panelText(63, "TIME", CHECK_COLOR);
    panelText(76, "OUT", CHECK_COLOR);
    panelText(91, "BLACK", WHITE_PIECE);
    panelText(103, "WINS", 0xFFE0);

  } else if (gameStatus == STATUS_BLACK_TIMEOUT) {
    panelText(63, "TIME", CHECK_COLOR);
    panelText(76, "OUT", CHECK_COLOR);
    panelText(91, "WHITE", WHITE_PIECE);
    panelText(103, "WINS", 0xFFE0);

  } else {
    panelText(timerEnabled && !gameOver ? 82 : 65, "PLAY", 0x07E0);
  }

  tft.drawFastHLine(130, 116, 28, 0x7BEF);
  panelText(119, "RST", 0xFFE0);
}

// ================= لوحة الترقية =================
void drawPromotionPanel() {
  tft.fillRect(128, 0, 32, 128, PANEL_COLOR);

  panelText(5, "PROMO", 0xFFE0);

  const int types[4] = {5, 4, 3, 2};

  uint16_t pieceColor =
    (board[promotionY][promotionX].color == WHITE_PLAYER)
    ? WHITE_PIECE : BLACK_PIECE;

  for (int i = 0; i < 4; i++) {
    int cy = 27 + i * 23;

    if (i == promotionChoice)
      tft.drawRect(129, cy - 10, 30, 20, CURSOR_COLOR);

    drawMiniPieceIcon(types[i], 144, cy, pieceColor);
  }

  panelText(116, "PRESS");
}

// ================= رسم الرقعة =================
void drawBoard() {
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      int sx = displayX(x);
      int sy = displayY(y);

      drawSquare(x, y);

      // تمييز مربعي بداية ونهاية آخر نقلة، مع احترام اتجاه الرقعة.
      // لا نعرضه أثناء مراجعة حالة تاريخية حتى لا نُظهر نقلة غير صحيحة.
      if (!reviewingGame &&
          ((x == lastMoveFromX && y == lastMoveFromY) ||
           (x == lastMoveToX && y == lastMoveToY))) {
        tft.drawRect(sx * CELL + 1, sy * CELL + 1,
                     CELL - 2, CELL - 2, 0xFD20); // برتقالي
        tft.drawRect(sx * CELL + 2, sy * CELL + 2,
                     CELL - 4, CELL - 4, 0xFD20);
      }

      if (board[y][x].type == 6 &&
          board[y][x].color == turn &&
          inCheck(turn)) {
        tft.drawRect(
          sx * CELL + 1,
          sy * CELL + 1,
          CELL - 2,
          CELL - 2,
          CHECK_COLOR
        );
      }

      if (selectedX >= 0 &&
          legalMove(selectedX, selectedY, x, y)) {

        int cx = sx * CELL + 8;
        int cy = sy * CELL + 8;

        if (board[y][x].type == 0)
          tft.fillCircle(cx, cy, 2, MOVE_DOT);
        else
          tft.drawCircle(cx, cy, 6, MOVE_DOT);
      }

      drawPiece(x, y);
    }
  }

  if (selectedX >= 0) {
    int px = displayX(selectedX) * CELL;
    int py = displayY(selectedY) * CELL;

    tft.drawRect(
      px + 1, py + 1,
      CELL - 2, CELL - 2,
      SELECT_COLOR
    );

    tft.drawRect(
      px + 2, py + 2,
      CELL - 4, CELL - 4,
      SELECT_COLOR
    );
  }

  int px = displayX(cursorX) * CELL;
  int py = displayY(cursorY) * CELL;

  tft.drawRect(px, py, CELL, CELL, CURSOR_COLOR);
  tft.drawRect(
    px + 1, py + 1,
    CELL - 2, CELL - 2,
    CURSOR_COLOR
  );

  if (promotionPending)
    drawPromotionPanel();
  else
    drawPanel();
}

// ================= صفحة الشطرنج للجوال =================
static const char PHONE_CHESS_PAGE[] PROGMEM = R"rawliteral(
<!doctype html><html lang="ar" dir="rtl"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no"><meta name="theme-color" content="#101827"><title>شطرنج ESP32</title>
<style>
*{box-sizing:border-box}body{margin:0;min-height:100vh;background:radial-gradient(circle at top,#26364d 0,#111827 58%,#0b1220 100%);color:#f8fafc;font-family:Arial,sans-serif;text-align:center;padding:14px 10px 22px}
.wrap{width:min(100%,480px);margin:auto}header{display:flex;align-items:center;justify-content:center;gap:9px;margin:4px 0 14px}h2{font-size:23px;letter-spacing:1px;margin:0;color:#f8d477}.crown{font-size:25px;color:#f8d477}
.players{display:grid;grid-template-columns:1fr;gap:8px;margin:0 auto 12px}.player{display:flex;align-items:center;justify-content:space-between;padding:10px 13px;border:1px solid #34445c;background:#1b2738;border-radius:13px;min-height:54px;transition:.15s}.player.active{border-color:#f4c95d;box-shadow:0 0 0 2px #f4c95d25;background:#27364a}.who{display:flex;align-items:center;gap:9px;font-weight:700}.dot{width:13px;height:13px;border-radius:50%;display:inline-block;border:1px solid #9ca3af}.dot.white{background:#fff}.dot.black{background:#111;border:1px solid #aaa}.clock{font-size:21px;font-weight:700;font-variant-numeric:tabular-nums;letter-spacing:1px;color:#e5e7eb}.clock.hidden{display:none}
#status{margin:0 auto 12px;padding:9px 12px;border-radius:10px;background:#111c2c;color:#dbeafe;font-size:15px;min-height:38px;display:flex;align-items:center;justify-content:center}
#board{width:min(92vw,440px);aspect-ratio:1;display:grid;grid-template-columns:repeat(8,minmax(0,1fr));grid-template-rows:repeat(8,minmax(0,1fr));margin:auto;border:5px solid #d7dce4;border-radius:9px;overflow:hidden;box-shadow:0 12px 32px #0008;touch-action:manipulation;background:#d7dce4}
.sq{display:flex;align-items:center;justify-content:center;min-width:0;min-height:0;overflow:hidden;font-size:clamp(25px,8.6vw,46px);padding:0;line-height:1;user-select:none;position:relative;cursor:pointer}.light{background:#eee5d5}.dark{background:#8b654b}.selected{outline:4px solid #facc15;outline-offset:-4px;z-index:1}.last{box-shadow:inset 0 0 0 4px #e9ad36}.piece{display:block;line-height:1;font-family:"DejaVu Sans","Segoe UI Symbol",serif;transform:translateY(-1px);filter:drop-shadow(0 2px 1px #0005)}.piece.p1{transform:scale(.92) translateY(-1px)}.piece.p2{transform:scale(1.04) translateY(-1px)}.piece.p3{transform:scale(1.08) translateY(-1px)}.piece.p4{transform:scale(.98) translateY(-1px)}.piece.p5{transform:scale(1.13) translateY(-1px)}.piece.p6{transform:scale(1.12) translateY(-1px)}.whitePiece{color:#fff;text-shadow:0 2px 2px #202020,1px 0 #333,-1px 0 #333,0 -1px #333}.blackPiece{color:#171717;text-shadow:0 1px 1px #fff9,0 0 2px #fff8}
#choosePanel{margin:0 auto 12px;padding:15px;background:#1b2738;border:1px solid #465873;border-radius:15px}#choosePanel h3{margin:0 0 12px;color:#f8d477;font-size:18px}.chooseBtns{display:flex;gap:9px}.chooseBtns button{flex:1;border:1px solid #64748b;border-radius:11px;padding:12px 7px;font-size:15px;font-weight:bold;background:#26364d;color:#fff}.chooseBtns button:active{transform:scale(.98)}#choosePanel small{display:block;color:#aebed1;margin-top:10px;font-size:12px}.hiddenPanel{display:none}
#hint{margin:13px auto 0;color:#b9c7d9;font-size:13px;line-height:1.6}.footer{margin:12px auto 0;color:#7f91a9;font-size:11px}
</style></head><body><main class="wrap"><header><span class="crown">♛</span><h2>شطرنج ESP32</h2><span class="crown">♚</span></header>
<div class="players"><div id="whitePlayer" class="player"><span class="who"><i class="dot white"></i> ESP32 — الأبيض</span><span id="whiteClock" class="clock hidden">--:--</span></div><div id="blackPlayer" class="player"><span class="who"><i class="dot black"></i> أنت — الأسود</span><span id="blackClock" class="clock hidden">--:--</span></div></div>
<div id="choosePanel"><h3>اختر لونك قبل بداية المباراة</h3><div class="chooseBtns"><button onclick="chooseColor(1)">♔ ألعب بالأبيض</button><button onclick="chooseColor(-1)">♚ ألعب بالأسود</button></div><small>لو اخترت الأبيض يبدأ دورك، ولو اخترت الأسود يبدأ ESP32.</small></div><div id="status">جاري الاتصال بالجهاز...</div><div id="board" class="hiddenPanel" aria-label="رقعة الشطرنج"></div><div id="hint">اختر اللون الذي تريد اللعب به.</div><div class="footer">متصل مباشرة بلوحة ESP32 عبر Wi-Fi</div></main>
<script>
const boardEl=document.getElementById('board'),statusEl=document.getElementById('status');
const white=['','♙','♘','♗','♖','♕','♔'],black=['','♟','♞','♝','♜','♛','♚'];
const whiteClock=document.getElementById('whiteClock'),blackClock=document.getElementById('blackClock');
const whitePlayer=document.getElementById('whitePlayer'),blackPlayer=document.getElementById('blackPlayer');
const choosePanel=document.getElementById('choosePanel'),hintEl=document.getElementById('hint');
let selected=-1,lastKey='',current=null,phoneColor=0;
function fmt(ms){let sec=Math.ceil(Math.max(0,ms)/1000),m=Math.floor(sec/60),s=sec%60;return String(m).padStart(2,'0')+':'+String(s).padStart(2,'0');}
function draw(s){current=s;phoneColor=s.pc||0;choosePanel.classList.toggle('hiddenPanel',!!s.picked);boardEl.classList.toggle('hiddenPanel',!s.picked);hintEl.textContent=!s.picked?'اختر اللون الذي تريد اللعب به.':(phoneColor===1?'أنت تلعب بالأبيض. اختر إحدى قطعك ثم اختر المربع الذي تريد نقله إليه.':'أنت تلعب بالأسود. اختر إحدى قطعك ثم اختر المربع الذي تريد نقله إليه.');
whiteClock.classList.toggle('hidden',!s.te);blackClock.classList.toggle('hidden',!s.te);
if(s.te){whiteClock.textContent=fmt(s.wt);blackClock.textContent=fmt(s.bt);}
whitePlayer.querySelector('.who').innerHTML='<i class="dot white"></i> '+(phoneColor===1?'أنت — الأبيض':'ESP32 — الأبيض');
blackPlayer.querySelector('.who').innerHTML='<i class="dot black"></i> '+(phoneColor===-1?'أنت — الأسود':'ESP32 — الأسود');
whitePlayer.classList.toggle('active',!!s.picked&&!s.over&&s.t===1);blackPlayer.classList.toggle('active',!!s.picked&&!s.over&&s.t===-1);
if(!s.picked){statusEl.textContent='حدد اللون الذي تريد اللعب به';return;}
let key=s.b.join(',')+'|'+s.t+'|'+s.over+'|'+s.lf+'|'+s.lt+'|'+phoneColor;
if(key!==lastKey){lastKey=key;boardEl.innerHTML='';
// لون اللاعب المختار يظهر أسفل الشاشة، مع بقاء جميع المربعات متساوية.
for(let i=0;i<64;i++){let bi=phoneColor===-1?63-i:i,v=s.b[bi],el=document.createElement('div');el.className='sq '+(((Math.floor(i/8)+i%8)%2===0)?'light':'dark');if(bi===selected)el.classList.add('selected');if(bi===s.lf||bi===s.lt)el.classList.add('last');if(v){let piece=document.createElement('span');piece.className='piece p'+Math.abs(v)+' '+(v>0?'whitePiece':'blackPiece');piece.textContent=v>0?white[v]:black[-v];el.appendChild(piece);}el.onclick=()=>tap(bi);boardEl.appendChild(el);}}
statusEl.textContent=s.over?s.msg:(s.t===phoneColor?'دورك — '+(phoneColor===1?'الأبيض':'الأسود'):'دور ESP32 — '+(phoneColor===1?'الأسود':'الأبيض'));}
async function chooseColor(c){try{statusEl.textContent='جاري بدء المباراة...';let r=await fetch('/choose?color='+c,{method:'POST'});let j=await r.json();if(!j.ok)statusEl.textContent=j.error||'تعذر اختيار اللون';lastKey='';poll();}catch(e){statusEl.textContent='انقطع الاتصال بالجهاز';}}
async function tap(i){if(!current||!current.picked||current.over||current.t!==phoneColor)return;let v=current.b[i],own=phoneColor===1?v>0:v<0;if(selected<0){if(own){selected=i;lastKey='';draw(current);}return;}if(i===selected){selected=-1;lastKey='';draw(current);return;}if(own){selected=i;lastKey='';draw(current);return;}let from=selected;selected=-1;try{let r=await fetch('/move?from='+from+'&to='+i,{method:'POST'});let j=await r.json();if(!j.ok)statusEl.textContent=j.error||'نقلة غير قانونية';}catch(e){statusEl.textContent='انقطع الاتصال بالجهاز';}lastKey='';poll();}
async function poll(){try{let r=await fetch('/state',{cache:'no-store'});draw(await r.json());}catch(e){statusEl.textContent='تعذر الاتصال بـ ESP32';}}
setInterval(poll,400);poll();
</script></body></html>
)rawliteral";

void sendPhoneGameState() {
  String json;
  json.reserve(500);
  json = "{\"b\":[";
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      Piece p = board[y][x];
      int value = p.type == 0 ? 0 : p.type * (p.color == WHITE_PLAYER ? 1 : -1);
      json += String(value);
      if (!(y == 7 && x == 7)) json += ',';
    }
  }
  json += "],\"t\":" + String(turn == WHITE_PLAYER ? 1 : -1);
  json += ",\"pc\":" + String(phonePlayerColor);
  json += ",\"picked\":" + String(phoneColorChosen ? "true" : "false");
  json += ",\"over\":" + String(gameOver ? "true" : "false");
  json += ",\"msg\":\"";
  if (gameOver) {
    if (gameStatus == STATUS_DRAW || gameStatus == STATUS_DRAW_KINGS) json += "تعادل";
    else if (gameStatus == STATUS_BLACK_MATE || gameStatus == STATUS_WHITE_TIMEOUT) json += "الأسود فاز";
    else if (gameStatus == STATUS_WHITE_MATE || gameStatus == STATUS_BLACK_TIMEOUT) json += "الأبيض فاز";
    else json += "انتهت المباراة";
  }
  json += "\",\"lf\":" + String(lastMoveFromY * 8 + lastMoveFromX);
  json += ",\"lt\":" + String(lastMoveToY * 8 + lastMoveToX);
  json += ",\"te\":" + String(timerEnabled ? "true" : "false");
  json += ",\"wt\":" + String(whiteTimeMs);
  json += ",\"bt\":" + String(blackTimeMs) + "}";
  chessServer.send(200, "application/json; charset=utf-8", json);
}

void startPhoneNetwork() {
  if (phoneServerStarted) return;
  WiFi.mode(WIFI_AP);
  delay(100);
  bool apStarted = WiFi.softAP(PHONE_AP_SSID, PHONE_AP_PASSWORD, 6, false, 4);
  if (!apStarted) {
    Serial.println("ERROR: WiFi Access Point failed to start");
    return;
  }
  delay(300);
  chessServer.on("/", HTTP_GET, []() {
    chessServer.send_P(200, "text/html; charset=utf-8", PHONE_CHESS_PAGE);
  });
  chessServer.on("/state", HTTP_GET, []() { sendPhoneGameState(); });
  chessServer.on("/choose", HTTP_POST, []() {
    if (!modeSelected || gameMode != MODE_PHONE || gameOver) {
      chessServer.send(409, "application/json", "{\"ok\":false,\"error\":\"اللعب غير متاح الآن\"}");
      return;
    }
    int chosen = chessServer.arg("color").toInt();
    if (chosen != WHITE_PLAYER && chosen != BLACK_PLAYER) {
      chessServer.send(400, "application/json", "{\"ok\":false,\"error\":\"اختيار غير صحيح\"}");
      return;
    }
    phonePlayerColor = chosen;
    phoneColorChosen = true;
    resetBoardState();
    cursorY = (phonePlayerColor == WHITE_PLAYER) ? 1 : 6;
    startGameClock();
    saveCurrentGame();
    drawBoard();
    chessServer.send(200, "application/json", "{\"ok\":true}");
  });
  chessServer.on("/move", HTTP_POST, []() {
    if (!modeSelected || gameMode != MODE_PHONE || gameOver || promotionPending) {
      chessServer.send(409, "application/json", "{\"ok\":false,\"error\":\"اللعب غير متاح الآن\"}");
      return;
    }
    int from = chessServer.arg("from").toInt();
    int to = chessServer.arg("to").toInt();
    if (!phoneColorChosen || turn != phonePlayerColor || from < 0 || from >= 64 || to < 0 || to >= 64) {
      chessServer.send(403, "application/json", "{\"ok\":false,\"error\":\"ليس دور الجوال\"}");
      return;
    }
    int x1 = from % 8, y1 = from / 8, x2 = to % 8, y2 = to / 8;
    if (board[y1][x1].type == 0 || board[y1][x1].color != phonePlayerColor || !legalMove(x1, y1, x2, y2)) {
      chessServer.send(400, "application/json", "{\"ok\":false,\"error\":\"نقلة غير قانونية\"}");
      return;
    }
    executeMove(x1, y1, x2, y2);
    if (promotionPending) {
      promotionChoice = 0; // ترقية الجوال تلقائيًا إلى وزير.
      completePromotion();
    }
    drawBoard();
    chessServer.send(200, "application/json", "{\"ok\":true}");
  });
  chessServer.begin();
  phoneServerStarted = true;
  Serial.println("PHONE CHESS WIFI READY");
  Serial.print("WIFI NAME: "); Serial.println(PHONE_AP_SSID);
  Serial.print("WIFI PASSWORD: "); Serial.println(PHONE_AP_PASSWORD);
  Serial.print("OPEN: http://"); Serial.println(WiFi.softAPIP());
}

// ================= قائمة أوضاع اللعب =================
void drawModeMenu() {
  tft.fillScreen(PANEL_COLOR);
  tft.setTextColor(0xFFE0); tft.setTextSize(2); tft.setCursor(28, 8); tft.print("CHESS");
  tft.setTextSize(1); tft.setTextColor(TEXT_COLOR); tft.setCursor(29, 34); tft.print("SELECT GAME MODE");
  const char *names[3] = {"VS COMPUTER", "2 PLAYERS", "VS PHONE WIFI"};
  for (int i = 0; i < 3; i++) {
    int y = 51 + i * 24;
    if (menuCursor == i) {
      tft.fillRoundRect(12, y, 136, 20, 4, 0x2D6B);
      tft.drawRoundRect(12, y, 136, 20, 4, CURSOR_COLOR);
    } else tft.drawRoundRect(12, y, 136, 20, 4, 0x7BEF);
    tft.setTextColor(WHITE_PIECE); tft.setCursor(i == 1 ? 43 : 28, y + 7); tft.print(names[i]);
  }
}

// ================= قائمة صعوبة الكمبيوتر =================
void drawDifficultyMenu() {
  tft.fillScreen(PANEL_COLOR);

  tft.setTextColor(0xFFE0);
  tft.setTextSize(2);
  tft.setCursor(15, 15);
  tft.print("DIFFICULTY");

  const char *names[3] = {"EASY", "MEDIUM", "HARD"};

  for (int i = 0; i < 3; i++) {
    int y = 48 + i * 25;

    if (difficultyCursor == i) {
      tft.fillRoundRect(25, y, 110, 21, 4, 0x2D6B);
      tft.drawRoundRect(25, y, 110, 21, 4, CURSOR_COLOR);
    } else {
      tft.drawRoundRect(25, y, 110, 21, 4, 0x7BEF);
    }

    tft.setTextSize(1);
    tft.setTextColor(WHITE_PIECE);
    tft.setCursor(60, y + 7);
    tft.print(names[i]);
  }
}

// ================= قائمة لون اللاعب ضد الكمبيوتر =================
void drawColorMenu() {
  tft.fillScreen(PANEL_COLOR);

  tft.setTextColor(0xFFE0);
  tft.setTextSize(2);
  tft.setCursor(22, 12);
  tft.print("BOT COLOR");

  const char *names[3] = {"BOT WHITE", "BOT BLACK", "RANDOM"};

  for (int i = 0; i < 3; i++) {
    int y = 43 + i * 25;
    if (colorCursor == i) {
      tft.fillRoundRect(12, y, 136, 21, 4, 0x2D6B);
      tft.drawRoundRect(12, y, 136, 21, 4, CURSOR_COLOR);
    } else {
      tft.drawRoundRect(12, y, 136, 21, 4, 0x7BEF);
    }
    tft.setTextSize(1);
    tft.setTextColor(WHITE_PIECE);
    tft.setCursor(48, y + 7);
    tft.print(names[i]);
  }
}

// ================= قائمة طريقة عرض وضع اللاعبين =================
void drawViewMenu() {
  tft.fillScreen(PANEL_COLOR);
  tft.setTextColor(0xFFE0);
  tft.setTextSize(2);
  tft.setCursor(20, 8);
  tft.print("2P VIEW");

  const char *names[3] = {
    "ONE SIDE", "TWO SIDES", "PIECES ONLY"
  };

  for (int i = 0; i < 3; i++) {
    int y = 35 + i * 27;
    if (viewCursor == i) {
      tft.fillRoundRect(8, y, 144, 22, 4, 0x2D6B);
      tft.drawRoundRect(8, y, 144, 22, 4, CURSOR_COLOR);
    } else {
      tft.drawRoundRect(8, y, 144, 22, 4, 0x7BEF);
    }
    tft.setTextSize(1);
    tft.setTextColor(WHITE_PIECE);
    tft.setCursor(43, y + 7);
    tft.print(names[i]);
  }
}

// ================= قائمة المؤقت =================
void drawTimerMenu() {
  tft.fillScreen(PANEL_COLOR);

  tft.setTextColor(0xFFE0);
  tft.setTextSize(2);
  tft.setCursor(35, 12);
  tft.print("TIMER");

  for (int i = 0; i < TIMER_OPTION_COUNT; i++) {
    int y = 34 + i * 18;
    if (timerCursor == i) {
      tft.fillRoundRect(20, y, 120, 17, 3, 0x2D6B);
      tft.drawRoundRect(20, y, 120, 17, 3, CURSOR_COLOR);
    } else {
      tft.drawRoundRect(20, y, 120, 17, 3, 0x7BEF);
    }
    tft.setTextSize(1);
    tft.setTextColor(WHITE_PIECE);
    tft.setCursor(58, y + 5);
    tft.print(TIMER_NAMES[i]);
  }
}

// ================= تشغيل المؤقت =================
void startGameClock() {
  initialTimeMs = TIMER_OPTIONS[timerCursor];
  timerEnabled = (initialTimeMs > 0);
  whiteTimeMs = initialTimeMs;
  blackTimeMs = initialTimeMs;
  lastClockUpdate = millis();
  lastClockDisplaySecond = 0xFFFFFFFFUL;
}

void updateClock() {
  if (!modeSelected || !timerEnabled || gameOver) {
    lastClockUpdate = millis();
    return;
  }

  unsigned long now = millis();
  unsigned long elapsed = now - lastClockUpdate;
  lastClockUpdate = now;

  unsigned long *activeTime =
    (turn == WHITE_PLAYER) ? &whiteTimeMs : &blackTimeMs;

  if (elapsed >= *activeTime) {
    *activeTime = 0;
    gameOver = true;
    gameStatus = (turn == WHITE_PLAYER)
      ? STATUS_WHITE_TIMEOUT : STATUS_BLACK_TIMEOUT;
    selectedX = -1;
    selectedY = -1;
    Serial.println(turn == WHITE_PLAYER
      ? "WHITE TIME OUT - BLACK WINS"
      : "BLACK TIME OUT - WHITE WINS");
    if (showingMoveLog) drawMoveLog();
    else drawBoard();
  } else {
    *activeTime -= elapsed;
    unsigned long displaySecond = (*activeTime + 999UL) / 1000UL;
    if (displaySecond != lastClockDisplaySecond) {
      lastClockDisplaySecond = displaySecond;
      if (!showingMoveLog) drawPanel();
    }
  }
}

// ================= إعادة تهيئة الرقعة فقط =================
// لا تغيّر modeSelected ولا تعرض القائمة.
void resetBoardState() {
  moveHistoryCount = 0;
  moveHistoryScroll = 0;
  lastMoveFromX = lastMoveFromY = -1;
  lastMoveToX = lastMoveToY = -1;
  showingMoveLog = false;
  reviewingGame = false;
  showingCaptured = false;
  capturedWhiteCount = capturedBlackCount = 0;
  reviewStateCount = 0;
  setupBoard();

  cursorX = 4;
  cursorY = (gameMode == MODE_COMPUTER &&
             humanColor == BLACK_PLAYER) ? 1 : 6;

  selectedX = -1;
  selectedY = -1;

  turn = WHITE_PLAYER;

  gameOver = false;
  gameStatus = STATUS_PLAYING;

  promotionPending = false;
  promotionX = -1;
  promotionY = -1;
  promotionChoice = 0;

  kingMoved[0] = false;
  kingMoved[1] = false;

  for (int c = 0; c < 2; c++) {
    rookMoved[c][0] = false;
    rookMoved[c][1] = false;
  }

  enPassantX = -1;
  enPassantY = -1;

  whiteTimeMs = initialTimeMs;
  blackTimeMs = initialTimeMs;
  lastClockUpdate = millis();
  lastClockDisplaySecond = 0xFFFFFFFFUL;

  saveReviewState();
  Serial.println("GAME RESET");

  drawBoard();
}

// ================= بدء وضع اللعب =================
void startSelectedMode() {
  if (menuCursor == 0) {
    gameMode = MODE_COMPUTER;
    selectingDifficulty = true;
    difficultyCursor = (int)computerDifficulty;
    drawDifficultyMenu();
    return;
  }
  if (menuCursor == 1) {
    gameMode = MODE_TWO_PLAYERS;
    selectingView = true;
    viewCursor = twoPlayerView;
    drawViewMenu();
    return;
  }
  gameMode = MODE_PHONE;
  phonePlayerColor = BLACK_PLAYER;
  phoneColorChosen = false;
  selectingTimer = true;
  timerCursor = 0;
  drawTimerMenu();
}

// ================= الرجوع للقائمة =================
void returnToMainMenu() {
  resetBoardState();
  chessPrefs.begin("esp-chess", false);
  chessPrefs.remove("game");
  chessPrefs.end();

  modeSelected = false;
  menuCursor = 0;
  selectingDifficulty = false;
  selectingColor = false;
  selectingTimer = false;
  selectingView = false;
  timerEnabled = false;
  initialTimeMs = 0;

  selectedX = -1;
  selectedY = -1;

  Serial.println("RETURN TO MAIN MENU");

  drawModeMenu();
}

// ================= ذكاء الكمبيوتر =================
int pieceValue(int type) {
  switch (type) {
    case 1: return 10;
    case 2: return 30;
    case 3: return 30;
    case 4: return 50;
    case 5: return 90;
    case 6: return 900;
    default: return 0;
  }
}

int scoreComputerMove(int x1, int y1, int x2, int y2) {
  Piece moving = board[y1][x1];
  Piece target = board[y2][x2];

  int score = 0;

  if (target.type != 0)
    score += pieceValue(target.type) * 10;

  int centerDistance =
    abs(2 * x2 - 7) + abs(2 * y2 - 7);

  score += (14 - centerDistance) * 2;

  if (moving.type == 1) {
    int advance = (moving.color == BLACK_PLAYER)
      ? (y2 - y1) : (y1 - y2);
    score += advance * 3;
  }

  score += random(0, 5);

  return score;
}

// تقييم أعمق نسبياً للمستوى الصعب مع إعادة الرقعة لحالتها الأصلية.
int scoreHardComputerMove(int x1, int y1, int x2, int y2) {
  Piece moving = board[y1][x1];
  Piece target = board[y2][x2];

  int score = scoreComputerMove(x1, y1, x2, y2);

  int opponentColor = -moving.color;

  bool enPassant =
    moving.type == 1 &&
    x1 != x2 &&
    target.type == 0 &&
    x2 == enPassantX &&
    y2 == enPassantY;

  bool castle = moving.type == 6 && abs(x2 - x1) == 2;

  int capturedPawnY = -1;
  Piece capturedPawn = {0, 0};

  // تنفيذ مؤقت للنقلة حتى يمكن تقييم الكش والهجمات.
  board[y2][x2] = moving;
  board[y1][x1] = {0, 0};

  if (enPassant) {
    capturedPawnY = y2 + ((moving.color == WHITE_PLAYER) ? 1 : -1);
    capturedPawn = board[capturedPawnY][x2];
    board[capturedPawnY][x2] = {0, 0};
    score += pieceValue(1) * 10;
  }

  if (castle) {
    if (x2 == 6) {
      board[y2][5] = board[y2][7];
      board[y2][7] = {0, 0};
    } else {
      board[y2][3] = board[y2][0];
      board[y2][0] = {0, 0};
    }
    score += 25;
  }

  // ترقية الجندي مؤقتاً إلى وزير عند الوصول لآخر صف.
  int promotedType = board[y2][x2].type;
  int promotionRow =
    (moving.color == WHITE_PLAYER) ? 0 : 7;
  if (moving.type == 1 && y2 == promotionRow)
    board[y2][x2].type = 5;

  if (inCheck(opponentColor)) {
    score += 80;
    if (!hasLegalMove(opponentColor))
      score += 500;
  }

  // معاقبة نقل القطعة إلى مربع يمكن للخصم مهاجمته.
  if (isAttacked(x2, y2, opponentColor))
    score -= pieceValue(board[y2][x2].type) * 8;

  // مكافأة الترقية.
  if (moving.type == 1 && y2 == promotionRow)
    score += 700;

  // استعادة القطع ومواقعها كما كانت تماماً.
  if (castle) {
    if (x2 == 6) {
      board[y2][7] = board[y2][5];
      board[y2][5] = {0, 0};
    } else {
      board[y2][0] = board[y2][3];
      board[y2][3] = {0, 0};
    }
  }

  board[y1][x1] = moving;
  board[y2][x2] = target;

  if (enPassant && capturedPawnY >= 0)
    board[capturedPawnY][x2] = capturedPawn;

  board[y2][x2].type = target.type;
  (void)promotedType;

  return score;
}

void computerTurn() {
  if (!modeSelected ||
      gameMode != MODE_COMPUTER ||
      gameOver ||
      promotionPending ||
      showingMoveLog ||
      turn != computerColor)
    return;

  delay(250);
  updateClock();
  if (gameOver) return;

  int bestX1 = -1;
  int bestY1 = -1;
  int bestX2 = -1;
  int bestY2 = -1;

  int bestScore = -32768;

  for (int y1 = 0; y1 < 8; y1++) {
    for (int x1 = 0; x1 < 8; x1++) {

      if (board[y1][x1].type == 0 ||
          board[y1][x1].color != computerColor)
        continue;

      for (int y2 = 0; y2 < 8; y2++) {
        for (int x2 = 0; x2 < 8; x2++) {

          if (!legalMove(x1, y1, x2, y2))
            continue;

          int score;

          if (computerDifficulty == EASY) {
            score = random(0, 1000);

          } else if (computerDifficulty == MEDIUM) {
            score = scoreComputerMove(x1, y1, x2, y2);

          } else {
            score = scoreHardComputerMove(x1, y1, x2, y2);
          }

          if (score > bestScore) {
            bestScore = score;

            bestX1 = x1;
            bestY1 = y1;
            bestX2 = x2;
            bestY2 = y2;
          }
        }
      }
    }
  }

  updateClock();
  if (gameOver) return;

  if (bestX1 >= 0) {
    cursorX = bestX2;
    cursorY = bestY2;

    executeMove(
      bestX1, bestY1,
      bestX2, bestY2
    );

    if (promotionPending) {
      promotionChoice = 0;
      completePromotion();
    }

    drawBoard();

    Serial.println("COMPUTER MOVE");
  }
}

// ================= زر الجويستيك =================
void handleButton() {
  bool pressed = (digitalRead(JOY_SW) == LOW);

  if (pressed && !buttonWasPressed) {
    buttonWasPressed = true;
    buttonPressStart = millis();
    longPressHandled = false;
  }

  // الضغط المطوّل يرجع خطوة في الإعدادات أو إلى القائمة أثناء اللعب.
  if (pressed && buttonWasPressed && !longPressHandled &&
      millis() - buttonPressStart >= 2000) {
    longPressHandled = true;

    if (modeSelected) {
      if (showingMoveLog || showingCaptured || reviewingGame) {
        showingMoveLog = showingCaptured = reviewingGame = false;
        returnToMainMenu();
      } else {
        showingMoveLog = true;
        moveHistoryScroll = max(0, moveHistoryCount - 9);
        drawMoveLog();
      }
    } else if (selectingTimer) {
      selectingTimer = false;
      if (gameMode == MODE_COMPUTER) {
        selectingColor = true;
        drawColorMenu();
      } else {
        selectingView = true;
        viewCursor = twoPlayerView;
        drawViewMenu();
      }
    } else if (selectingView) {
      selectingView = false;
      drawModeMenu();
    } else if (selectingColor) {
      selectingColor = false;
      selectingDifficulty = true;
      drawDifficultyMenu();
    } else if (selectingDifficulty) {
      selectingDifficulty = false;
      drawModeMenu();
    } else {
      menuCursor = 0;
      drawModeMenu();
    }
  }

  if (!pressed && buttonWasPressed) {
    unsigned long heldTime = millis() - buttonPressStart;

    if (!longPressHandled && heldTime >= 35 && heldTime < 2000) {
      if (!modeSelected) {
        if (selectingDifficulty) {
          computerDifficulty = (Difficulty)difficultyCursor;
          selectingDifficulty = false;
          selectingColor = true;
          colorCursor = 0;
          drawColorMenu();

        } else if (selectingColor) {
          botColorChoice = (BotColorChoice)colorCursor;

          if (botColorChoice == BOT_WHITE) {
            computerColor = WHITE_PLAYER;
            humanColor = BLACK_PLAYER;
          } else if (botColorChoice == BOT_BLACK) {
            computerColor = BLACK_PLAYER;
            humanColor = WHITE_PLAYER;
          } else {
            computerColor = random(0, 2) == 0
              ? WHITE_PLAYER : BLACK_PLAYER;
            humanColor = -computerColor;
          }

          selectingColor = false;
          selectingTimer = true;
          timerCursor = 3;
          drawTimerMenu();

        } else if (selectingView) {
          twoPlayerView = viewCursor;
          selectingView = false;
          selectingTimer = true;
          timerCursor = 3;
          drawTimerMenu();

        } else if (selectingTimer) {
          selectingTimer = false;
          modeSelected = true;
          resetBoardState();
          startGameClock();
          saveReviewState();
          saveCurrentGame();
          if (gameMode == MODE_PHONE) startPhoneNetwork();
          drawBoard();

          Serial.println(gameMode == MODE_COMPUTER ? "MODE: VS COMPUTER" :
                         gameMode == MODE_PHONE ? "MODE: VS PHONE WIFI" : "MODE: TWO PLAYERS");
          Serial.print("TIMER: ");
          Serial.println(TIMER_NAMES[timerCursor]);
          if (gameMode == MODE_COMPUTER) {
            Serial.print("HUMAN COLOR: ");
            Serial.println(humanColor == WHITE_PLAYER ? "WHITE" : "BLACK");
            Serial.print("COMPUTER COLOR: ");
            Serial.println(computerColor == WHITE_PLAYER ? "WHITE" : "BLACK");
          }
        } else {
          startSelectedMode();
        }

      } else if (showingMoveLog) {
        showingMoveLog = false;
        showingCaptured = true;
        drawCapturedPieces();

      } else if (showingCaptured) {
        showingCaptured = false;
        reviewingGame = true;
        reviewIndex = max(0, reviewStateCount - 1);
        drawReviewBoard();

      } else if (reviewingGame) {
        reviewingGame = false;
        drawBoard();

      } else if (promotionPending && !gameOver) {
        if (!(gameMode == MODE_COMPUTER && turn == computerColor) &&
            !(gameMode == MODE_PHONE && (!phoneColorChosen || turn == phonePlayerColor))) {
          completePromotion();
          drawBoard();
        }

      } else if (!gameOver &&
                 !(gameMode == MODE_COMPUTER && turn == computerColor) &&
                 !(gameMode == MODE_PHONE && (!phoneColorChosen || turn == phonePlayerColor))) {
        if (selectedX == -1) {
          Piece p = board[cursorY][cursorX];
          if (p.type != 0 && p.color == turn) {
            selectedX = cursorX;
            selectedY = cursorY;
          }

        } else if (cursorX == selectedX && cursorY == selectedY) {
          selectedX = -1;
          selectedY = -1;

        } else if (legalMove(selectedX, selectedY, cursorX, cursorY)) {
          executeMove(selectedX, selectedY, cursorX, cursorY);

        } else {
          Piece p = board[cursorY][cursorX];
          if (p.type != 0 && p.color == turn) {
            selectedX = cursorX;
            selectedY = cursorY;
          }
        }
        drawBoard();
      }
    }

    buttonWasPressed = false;
    longPressHandled = false;
  }
}

// ================= حركة الجويستيك =================
void handleJoystick() {
  if (millis() - lastMove < 170)
    return;

  int x = analogRead(JOY_X);
  int y = analogRead(JOY_Y);
  bool moved = false;

  if (reviewingGame) {
    if (x < 900 && reviewIndex > 0) { reviewIndex--; moved = true; }
    else if (x > 3000 && reviewIndex < reviewStateCount - 1) { reviewIndex++; moved = true; }
    if (moved) { lastMove = millis(); drawReviewBoard(); }
    return;
  }

  if (showingCaptured) return;

  if (showingMoveLog) {
    // محور X للأعلى والأسفل، مثل تحريك المؤشر على الرقعة.
    if (x < 900 && moveHistoryScroll > 0) {
      moveHistoryScroll--;
      moved = true;
    } else if (x > 3000 &&
               moveHistoryScroll < max(0, moveHistoryCount - 9)) {
      moveHistoryScroll++;
      moved = true;
    }
    if (moved) {
      lastMove = millis();
      drawMoveLog();
    }
    return;
  }

  if (!modeSelected) {
    if (selectingDifficulty) {
      if (x < 900 && difficultyCursor > 0) {
        difficultyCursor--; moved = true;
      } else if (x > 3000 && difficultyCursor < 2) {
        difficultyCursor++; moved = true;
      }
      if (moved) drawDifficultyMenu();

    } else if (selectingColor) {
      if (x < 900 && colorCursor > 0) {
        colorCursor--; moved = true;
      } else if (x > 3000 && colorCursor < 2) {
        colorCursor++; moved = true;
      }
      if (moved) drawColorMenu();

    } else if (selectingView) {
      if (x < 900 && viewCursor > 0) {
        viewCursor--; moved = true;
      } else if (x > 3000 && viewCursor < 2) {
        viewCursor++; moved = true;
      }
      if (moved) drawViewMenu();

    } else if (selectingTimer) {
      if (x < 900 && timerCursor > 0) {
        timerCursor--; moved = true;
      } else if (x > 3000 && timerCursor < TIMER_OPTION_COUNT - 1) {
        timerCursor++; moved = true;
      }
      if (moved) drawTimerMenu();

    } else {
      if (x < 900 && menuCursor > 0) {
        menuCursor--; moved = true;
      } else if (x > 3000 && menuCursor < 2) {
        menuCursor++; moved = true;
      }
      if (moved) drawModeMenu();
    }

    if (moved) lastMove = millis();
    return;
  }

  if ((gameMode == MODE_COMPUTER && turn == computerColor && !gameOver) ||
      (gameMode == MODE_PHONE && (!phoneColorChosen || turn == phonePlayerColor) && !gameOver))
    return;

  if (promotionPending) {
    if (x < 900) {
      promotionChoice--;
      if (promotionChoice < 0) promotionChoice = 3;
      moved = true;
    } else if (x > 3000) {
      promotionChoice++;
      if (promotionChoice > 3) promotionChoice = 0;
      moved = true;
    }

  } else if (!gameOver) {
    // نعكس اتجاهات الجويستيك مع منظور اللاعب في TWO SIDES.
    // عند دور الأسود تنعكس المحاور، وعند رجوع دور الأبيض تعود كما كانت.
    bool flipped = boardFlipped() ||
      (gameMode == MODE_TWO_PLAYERS &&
       twoPlayerView == 1 && turn == BLACK_PLAYER);

    // اليمين واليسار بمحور Y
    if (y < 900) {
      if (flipped) {
        if (cursorX > 0) cursorX--;
      } else {
        if (cursorX < 7) cursorX++;
      }
      moved = true;
    } else if (y > 3000) {
      if (flipped) {
        if (cursorX < 7) cursorX++;
      } else {
        if (cursorX > 0) cursorX--;
      }
      moved = true;
    }

    // الأعلى والأسفل بمحور X
    if (x < 900) {
      if (flipped) {
        if (cursorY < 7) cursorY++;
      } else {
        if (cursorY > 0) cursorY--;
      }
      moved = true;
    } else if (x > 3000) {
      if (flipped) {
        if (cursorY > 0) cursorY--;
      } else {
        if (cursorY < 7) cursorY++;
      }
      moved = true;
    }
  }

  if (moved) {
    lastMove = millis();
    drawBoard();
  }
}

// ================= الإعداد =================
void setup() {
  Serial.begin(115200);

  pinMode(JOY_SW, INPUT_PULLUP);

  analogReadResolution(12);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);

  setupBoard();

  modeSelected = false;
  menuCursor = 0;
  selectingDifficulty = false;
  selectingColor = false;
  selectingTimer = false;
  selectingView = false;
  timerCursor = 3;

  randomSeed(analogRead(34));
  loadSavedGame();

  // Keep the phone Wi-Fi access point active in every game mode.
  // This also helps keep the power bank from auto-shutting off.
  startPhoneNetwork();

  if (modeSelected) drawBoard();
  else drawModeMenu();

  Serial.println("CHESS READY");
  Serial.println("SELECT GAME MODE");
}

// ================= التشغيل =================
void loop() {
  if (phoneServerStarted) chessServer.handleClient();
  updateClock();
  handleJoystick();
  handleButton();
  updateClock();

  if (modeSelected &&
      gameMode == MODE_COMPUTER &&
      !gameOver &&
      !promotionPending &&
      turn == computerColor) {

    computerTurn();
  }
}