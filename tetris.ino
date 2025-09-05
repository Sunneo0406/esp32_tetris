#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLESecurity.h>
#include <cstdint>
#include "wish.cpp"

// 藍牙服務和特徵的 UUID
#define SERVICE_UUID        "4faf59a6-976e-67a2-c044-869700000000"
#define CHARACTERISTIC_UUID "a0329f59-700a-ae2e-5a3d-030600000000"

// ST7735 腳位設定
#define TFT_RST  0
#define TFT_CS   2
#define TFT_DC   1
#define TFT_DIN  6
#define TFT_CLK  4

// 顯示器設定
#define BOARD_WIDTH 16
#define BOARD_HEIGHT 20
#define BLOCK_SIZE 8
#define BOARD_X_OFFSET 0
#define BOARD_Y_OFFSET 0

// 遊戲狀態和控制
volatile int command = 0; // 0:無動作, 1:左移, 2:右移, 3:下移, 4:旋轉, 5:重啟
long lastMoveTime = 0;
int moveInterval = 500; // 方塊自動下落間隔 (毫秒)
bool gameStarted = false; // 新增遊戲狀態旗標
bool gameOver = false; // 新增遊戲結束旗標
bool welcomeScreenDisplayed = false; // 新增旗標來追蹤歡迎畫面是否已顯示

// 遊戲板
int board[BOARD_HEIGHT][BOARD_WIDTH] = {0};

// 各種俄羅斯方塊的形狀
const int shapes[7][4][4][2] = {
  // I 方塊
  {
    {{0, 0}, {1, 0}, {2, 0}, {3, 0}},
    {{1, 0}, {1, 1}, {1, 2}, {1, 3}},
    {{0, 0}, {1, 0}, {2, 0}, {3, 0}},
    {{1, 0}, {1, 1}, {1, 2}, {1, 3}}
  },
  // J 方塊
  {
    {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{1, 0}, {2, 0}, {1, 1}, {1, 2}},
    {{0, 1}, {1, 1}, {2, 1}, {2, 2}},
    {{1, 0}, {1, 1}, {0, 2}, {1, 2}}
  },
  // L 方塊
  {
    {{0, 1}, {1, 1}, {2, 1}, {2, 0}},
    {{1, 0}, {1, 1}, {1, 2}, {2, 2}},
    {{0, 1}, {0, 2}, {1, 1}, {2, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {1, 2}}
  },
  // O 方塊
  {
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}}
  },
  // S 方塊
  {
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{1, 0}, {1, 1}, {2, 1}, {2, 2}},
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{1, 0}, {1, 1}, {2, 1}, {2, 2}}
  },
  // T 方塊
  {
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{1, 0}, {1, 1}, {2, 1}, {1, 2}},
    {{0, 1}, {1, 1}, {2, 1}, {1, 2}},
    {{1, 0}, {0, 1}, {1, 1}, {1, 2}}
  },
  // Z 方塊
  {
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}},
    {{2, 0}, {1, 1}, {2, 1}, {1, 2}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}},
    {{2, 0}, {1, 1}, {2, 1}, {1, 2}}
  }
};

int colors[] = {
  ST77XX_CYAN, ST77XX_BLUE, ST77XX_ORANGE, ST77XX_YELLOW, ST77XX_GREEN, ST77XX_MAGENTA, ST77XX_RED
};

// 當前方塊
int currentPieceType;
int currentPieceRotation;
int currentPieceX;
int currentPieceY;

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// 藍牙特性寫入回調類
class MyCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
      std::string value(pCharacteristic->getValue().c_str());
      if (value.length() > 0) {
        command = value[0] - '0';
      }
    }
};

// --- 遊戲功能 ---

void showWelcomeScreen() {
  tft.fillScreen(ST77XX_BLACK);
  tft.drawRGBBitmap(0, 24, (const uint16_t*)wish, wish_WIDTH, wish_HEIGHT);
  welcomeScreenDisplayed = true;
}

void resetGame() {
  for (int y = 0; y < BOARD_HEIGHT; y++) {
    for (int x = 0; x < BOARD_WIDTH; x++) {
      board[y][x] = 0;
    }
  }
  tft.fillScreen(ST77XX_BLACK);
  tft.drawRect(BOARD_X_OFFSET - 1, BOARD_Y_OFFSET - 1, BOARD_WIDTH * BLOCK_SIZE + 2, BOARD_HEIGHT * BLOCK_SIZE + 2, ST77XX_BLUE);
  gameOver = false; // 重設遊戲結束旗標
  spawnPiece();
  gameStarted = true; // 遊戲開始
  welcomeScreenDisplayed = false; // 重設歡迎畫面旗標
}

void drawBoard() {
  for (int y = 0; y < BOARD_HEIGHT; y++) {
    for (int x = 0; x < BOARD_WIDTH; x++) {
      if (board[y][x] > 0) {
        tft.fillRect(BOARD_X_OFFSET + x * BLOCK_SIZE, BOARD_Y_OFFSET + y * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, colors[board[y][x] - 1]);
        tft.drawRect(BOARD_X_OFFSET + x * BLOCK_SIZE, BOARD_Y_OFFSET + y * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, ST77XX_WHITE);
      } else {
        tft.fillRect(BOARD_X_OFFSET + x * BLOCK_SIZE, BOARD_Y_OFFSET + y * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, ST77XX_BLACK);
      }
    }
  }
}

// 繪製方塊
void drawPiece(int type, int rotation, int x, int y, int color) {
  for (int i = 0; i < 4; i++) {
    int blockX = x + shapes[type][rotation][i][0];
    int blockY = y + shapes[type][rotation][i][1];
    if (blockX >= 0 && blockX < BOARD_WIDTH && blockY >= 0 && blockY < BOARD_HEIGHT) {
      tft.fillRect(BOARD_X_OFFSET + blockX * BLOCK_SIZE, BOARD_Y_OFFSET + blockY * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, color);
      tft.drawRect(BOARD_X_OFFSET + blockX * BLOCK_SIZE, BOARD_Y_OFFSET + blockY * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, ST77XX_WHITE);
    }
  }
}

// 擦除方塊 (只在移動時調用，用黑色方塊覆蓋)
void erasePiece(int type, int rotation, int x, int y) {
  for (int i = 0; i < 4; i++) {
    int blockX = x + shapes[type][rotation][i][0];
    int blockY = y + shapes[type][rotation][i][1];
    if (blockX >= 0 && blockX < BOARD_WIDTH && blockY >= 0 && blockY < BOARD_HEIGHT) {
      tft.fillRect(BOARD_X_OFFSET + blockX * BLOCK_SIZE, BOARD_Y_OFFSET + blockY * BLOCK_SIZE, BLOCK_SIZE, BLOCK_SIZE, ST77XX_BLACK);
    }
  }
}

bool checkCollision(int type, int rotation, int x, int y) {
  for (int i = 0; i < 4; i++) {
    int blockX = x + shapes[type][rotation][i][0];
    int blockY = y + shapes[type][rotation][i][1];

    if (blockX < 0 || blockX >= BOARD_WIDTH || blockY >= BOARD_HEIGHT) {
      return true;
    }
    if (blockY < 0) {
        continue;
    }
    if (board[blockY][blockX] > 0) {
      return true;
    }
  }
  return false;
}

void lockPiece() {
  for (int i = 0; i < 4; i++) {
    int blockX = currentPieceX + shapes[currentPieceType][currentPieceRotation][i][0];
    int blockY = currentPieceY + shapes[currentPieceType][currentPieceRotation][i][1];
    if (blockY >= 0) {
        board[blockY][blockX] = currentPieceType + 1;
    }
  }
  drawBoard(); // 鎖定方塊後重新繪製遊戲板
}

void clearLines() {
  int linesCleared = 0;
  for (int y = BOARD_HEIGHT - 1; y >= 0; y--) {
    bool fullLine = true;
    for (int x = 0; x < BOARD_WIDTH; x++) {
      if (board[y][x] == 0) {
        fullLine = false;
        break;
      }
    }
    if (fullLine) {
      linesCleared++;
      for (int moveY = y; moveY > 0; moveY--) {
        for (int x = 0; x < BOARD_WIDTH; x++) {
          board[moveY][x] = board[moveY - 1][x];
        }
      }
      for (int x = 0; x < BOARD_WIDTH; x++) {
        board[0][x] = 0;
      }
      y++;
    }
  }
  if (linesCleared > 0) {
    drawBoard(); // 消除行後重新繪製遊戲板
  }
}

void spawnPiece() {
  currentPieceType = random(7);
  currentPieceRotation = 0;
  currentPieceX = BOARD_WIDTH / 2 - 2;
  currentPieceY = 0;

  // 檢查是否遊戲結束
  if (checkCollision(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY)) {
      gameOver = true;
  }
}

void setup() {
  Serial.begin(115200);

  tft.initR(INITR_18BLACKTAB);
  tft.setRotation(0); 

  // 顯示歡迎畫面
  showWelcomeScreen();
  
  BLEDevice::init("MyESP32");
  BLEServer *pServer = BLEDevice::createServer();
  
  BLEService *pService = pServer->createService(SERVICE_UUID);
  BLECharacteristic *pCharacteristic = pService->createCharacteristic(
                                         CHARACTERISTIC_UUID,
                                         BLECharacteristic::PROPERTY_READ |
                                         BLECharacteristic::PROPERTY_WRITE
                                       );
  pCharacteristic->setCallbacks(new MyCallbacks());
  pService->start();
  BLEAdvertising *pAdvertising = pServer->getAdvertising();
  pAdvertising->start();
}

void loop() {
    // 如果遊戲已經結束，則只等待重啟指令
    if (gameOver) {
      if (!welcomeScreenDisplayed) {
        showWelcomeScreen();
      }
      if (command == 5) {
        resetGame();
        command = 0;
      }
      return;
    }
    
    // 檢查是否有啟動遊戲的指令
    if (command == 5 && !gameStarted) {
      resetGame();
      command = 0;
      return;
    }
    
    // 如果遊戲未啟動，則不執行遊戲邏輯
    if (!gameStarted) {
      return;
    }
    
    // 處理手動移動和旋轉的指令
    if (command != 0) {
      int newX = currentPieceX;
      int newY = currentPieceY;
      int newRotation = currentPieceRotation;
      switch (command) {
        case 1:
          newX--;
          break;
        case 2:
          newX++;
          break;
        case 3:
          newY++;
          break;
        case 4:
          newRotation = (currentPieceRotation + 1) % 4;
          break;
      }
      if (!checkCollision(currentPieceType, newRotation, newX, newY)) {
        // 在更新位置之前，先擦除舊位置的方塊
        erasePiece(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY);
        currentPieceX = newX;
        currentPieceY = newY;
        currentPieceRotation = newRotation;
        // 在更新位置之後，立即繪製新位置的方塊
        drawPiece(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY, colors[currentPieceType]);
      }
      command = 0;
    }
    
    // 處理方塊自動下落的邏輯
    if (millis() - lastMoveTime > moveInterval) {
      if (!checkCollision(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY + 1)) {
        // 方塊沒有碰撞，執行下落操作
        erasePiece(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY);
        currentPieceY++;
        drawPiece(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY, colors[currentPieceType]);
      } else {
        // 方塊碰撞，執行鎖定、清行、生成新方塊
        lockPiece();
        clearLines();
        spawnPiece();
        // 檢查新方塊是否會立即碰撞，若會，則遊戲結束
        if (checkCollision(currentPieceType, currentPieceRotation, currentPieceX, currentPieceY)) {
          gameOver = true;
        }
        // 不需要手動繪製新方塊，因為 spawnPiece 會在下次迴圈中處理
      }
      lastMoveTime = millis();
    }
}
