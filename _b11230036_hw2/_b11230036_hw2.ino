#include <SPI.h>
#include <MFRC522.h>

#define SS_PIN 10
#define RST_PIN 9

MFRC522 rfid(SS_PIN, RST_PIN);

// --- 元件腳位 ---
#define RED_LED_PIN 5   // 紅色 LED
#define GREEN_LED_PIN 6 // 綠色 LED
#define BUZZER_PIN 7    // 蜂鳴器

// 資料結構：用來儲存使用者資料
struct User {
  String id;
  String password;
  bool isAdmin;
};

// 全域變數
String adminUID = ""; // adminUID
User userList[10];        // 最多 10 筆
int userCount = 0;        // 目前使用者數
User* currentUser = NULL; // 目前登入的使用者
String inputBuffer = "";  // 串列輸入緩衝
bool serialInputCompleted = false;

// 狀態機
enum State {
  STATE_IDLE,          // 等待刷卡
  STATE_WAIT_PASSWORD, // 等待輸入密碼
  STATE_AUTHORIZED     // 已登入，等待功能指令
};
State currentState = STATE_IDLE;

// --- 前置宣告（供編譯器建立原型） ---
void checkSerialInput();
void handleIdleState();
void handlePasswordState();
void handleAuthorizedState();
void logout();
void printMenu();
int  findUserById(String id);
void listAllUsers();
void playErrorFeedback();
void playSuccessFeedback();

// ========== 小工具：讀一行 ==========
bool readLineBlocking(String &out) {
  bool gotLine = false;
  while (Serial.available() > 0) {
    char c = Serial.read();

    // 處理 CRLF / LF：忽略 '\r'，在 '\n' 觸發完成
    if (c == '\r') continue;
    if (c == '\n') {
      out = inputBuffer;
      inputBuffer = "";
      gotLine = true;
      break;
    }

    // 處理 Backspace（8）與 Delete（127）
    if (c == 8 || c == 127) {
      if (inputBuffer.length() > 0) inputBuffer.remove(inputBuffer.length() - 1);
      continue;
    }

    // 一般字元
    inputBuffer += c;
  }
  return gotLine && out.length() > 0; // 空行不算
}

// ========== 小工具：讀一張卡並回傳 UID(大寫連續HEX) ==========
bool readOneCardBlocking(String &uidOut) {
  while (true) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {

      uint8_t sz = rfid.uid.size;
      if (sz == 0 || sz > 10) sz = 10;

      uint8_t buf[10];
      for (uint8_t i = 0; i < sz; ++i) buf[i] = rfid.uid.uidByte[i]; // 先複製

      // （可選）保留這三行 debug 方便你之後查問題
      // Serial.print("[DBG] size="); Serial.println(sz);
      // Serial.print("[DBG] raw: "); for (uint8_t i=0;i<sz;++i){Serial.print(buf[i],HEX);Serial.print(' ');} Serial.println();

      String id = "";
      for (uint8_t i = 0; i < sz; ++i) {
        if (buf[i] < 0x10) id += '0';
        id += String(buf[i], HEX);
      }
      id.toUpperCase();
      uidOut = id;

      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return true;
    }
    delay(5);
  }
}

void setup() {
  Serial.begin(9600);
  while (!Serial) {}


  pinMode(SS_PIN, OUTPUT);
  digitalWrite(SS_PIN, HIGH);

  SPI.begin();
  rfid.PCD_Init();

  // 初始化 LED 和蜂鳴器腳位
  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  delay(50);

  Serial.println("請刷入第一張卡片，以設為管理員...");
  readOneCardBlocking(adminUID);

  // 必須是非空 UID 才收
  while (adminUID.length() == 0) {
    Serial.println("[DBG] adminUID is empty, please tap again...");
    delay(100);
    readOneCardBlocking(adminUID);
  }

  // 你的使用者清單初始化（示例）
  userList[0].id = adminUID;
  userList[0].password = "admin";
  userList[0].isAdmin  = true;
  userCount = 1;

  Serial.println("---------------------");
  Serial.println("管理員卡片設定完成！");
  Serial.print("Admin ID: ");          // 兩段印，避免字串相加的坑
  Serial.println(adminUID);
  Serial.println("---------------------");

  Serial.println("系統準備完成，請刷卡...");
}

void loop() {
  // 檢查是否有來自串列埠的輸入
  checkSerialInput();

  // 根據目前狀態執行對應的函式
  switch (currentState) {
    case STATE_IDLE:
      handleIdleState();
      break;
    case STATE_WAIT_PASSWORD:
      handlePasswordState();
      break;
  //   case STATE_AUTHORIZED:
  //     handleAuthorizedState();
  //     break;
  }
}

// --- 狀態處理函式 ---

/**
 * 狀態 1: 等待刷卡 (STATE_IDLE)
 * 處理 RFID 卡片感應
 */
void handleIdleState() {

      String scanned;
      delay(1000);
      readOneCardBlocking(scanned);
      Serial.print("讀取到卡片 ID: ");
      Serial.println(scanned); 

    int userIndex = findUserById(scanned);

    if (userIndex != -1) {
      // 有相同帳號ID -> 請使用者輸入密碼
      Serial.println("帳號存在，請輸入密碼：");
      currentUser = &userList[userIndex]; // 紀錄是哪位使用者
      currentState = STATE_WAIT_PASSWORD; // 轉換到「等待密碼」狀態
    } else {
      // 沒有相同帳號ID -> 紅燈/蜂鳴器
      Serial.println("錯誤：找不到此 ID。");
      playErrorFeedback();
    }

    rfid.PICC_HaltA(); // 停止讀取
    rfid.PCD_StopCrypto1(); // 停止加密（和 readOneCardBlocking 保持一致）
}

/**
 * 狀態 2: 等待輸入密碼 (STATE_WAIT_PASSWORD)
 * 處理 序列埠 的密碼輸入
 */
void handlePasswordState() {
  if (serialInputCompleted) {
    String inputPassword = inputBuffer;

    // 密碼檢查
    if (currentUser && inputPassword.equals(currentUser->password)) {
      // 密碼正確 -> 綠燈/蜂鳴器 & 開啟授權
      playSuccessFeedback();
      Serial.println("登入成功！");
      currentState = STATE_AUTHORIZED; // 轉換到「已授權」狀態
      printMenu(); // 顯示功能選單
    } else {
      // 密碼錯誤 -> 紅燈/蜂鳴器 & 回步驟一
      Serial.println("錯誤：密碼錯誤。");
      playErrorFeedback();

      // 登出前，必須先將目前感應的卡片掛斷
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      // --- !! 修改結束 !! ---

      logout(); // 登出並回到 IDLE 狀態
    }

    // 清除緩衝區
    serialInputCompleted = false;
    inputBuffer = "";
  }
}

/**
 * 狀態 3: 已授權 (STATE_AUTHORIZED)
 * 處理 序列埠 的功能指令
 */
// void handleAuthorizedState() {
//   if (serialInputCompleted) {
//      String command = inputBuffer;
//      Serial.println("接收到指令: " + command);

//      if (currentUser && currentUser->isAdmin) {
//        // --- 管理員功能 ---
//        if (command.startsWith("ADD")) {
//         // --- !! 在這裡加入重置 !! ---
//         // 讀卡前，強制重置 MFRC522 模組，確保狀態乾淨
//         Serial.println("正在重置 MFRC522 模組...");
//         digitalWrite(RST_PIN, LOW);
//         delay(50);
//         digitalWrite(RST_PIN, HIGH);
//         delay(50);
//         rfid.PCD_Init();
//         // --- !! 修改結束 !! ---
//         // 1) 請刷要新增的卡
//         Serial.println("請刷要新增的卡片...");
//         String newUID;
//         readOneCardBlocking(newUID);
//         Serial.println("新卡 UID: " + newUID);

//         // 2) 檢查是否存在
//         if (findUserById(newUID) != -1) {
//           Serial.println("新增失敗：已存在相同 ID。");
//           playErrorFeedback();
//         } else if (userCount >= 10) {
//           Serial.println("新增失敗：清單已滿。");
//           playErrorFeedback();
//         } else {
//           // 3) 讀取新密碼
//           Serial.print("請輸入新卡密碼: ");
//           String np = Serial.readStringUntil('\n');

//           // 4) 寫入
//           userList[userCount].id = newUID;
//           userList[userCount].password = np;
//           userList[userCount].isAdmin = false;
//           userCount++;

//           Serial.println("新增成功");
//           playSuccessFeedback();
//         }
//       }
//       else if (command.startsWith("REMOVE")) {
//         // 解析數字 X（格式：REMOVE X）
//         int spacePos = command.indexOf(' ');
//         if (spacePos < 0) {
//           Serial.println("格式錯誤：用法為 REMOVE X");
//           playErrorFeedback();
//         } else {
//           int x = command.substring(spacePos + 1).toInt(); // 使用者看到的是 1-based
//           int idx = x - 1;
//           if (idx < 0 || idx >= userCount) {
//             Serial.println("刪除失敗：索引超出範圍。");
//             playErrorFeedback();
//           } else if (userList[idx].isAdmin) {
//             Serial.println("刪除失敗：不可刪除管理員。");
//             playErrorFeedback();
//           } else {
//             // 後面往前移
//             for (int i = idx; i + 1 < userCount; ++i) userList[i] = userList[i + 1];
//             userCount--;
//             Serial.println("刪除成功");
//             playSuccessFeedback();
//           }
//         }
//       }
//       else if (command == "LIST") {
//         listAllUsers();
//         Serial.println("列出完成");
//         playSuccessFeedback();
//       }
//       else if (command.startsWith("EDITADMIN")) {
//         int spacePos = command.indexOf(' ');
//         if (spacePos < 0) {
//           Serial.println("格式錯誤：用法為 EDITADMIN X");
//           playErrorFeedback();
//         } else {
//           int x = command.substring(spacePos + 1).toInt();
//           int idx = x - 1;
//           if (idx < 0 || idx >= userCount) {
//             Serial.println("變更失敗：索引超出範圍。");
//             playErrorFeedback();
//           } else {
//             // 把所有人 isAdmin 清成 false，再把 idx 設為 true
//             for (int i = 0; i < userCount; ++i) userList[i].isAdmin = false;
//             userList[idx].isAdmin = true;
//             Serial.println("變更成功");
//             playSuccessFeedback();
//           }
//         }
//       }
//       else {
//         Serial.println("錯誤：未知的管理員指令。");
//         playErrorFeedback();
//       }

//     } else if (currentUser) {
//       // --- 一般使用者功能 ---
//       if (command.startsWith("UPDATE")) {
//         Serial.print("請輸入第一次新密碼: ");
//         String p1;
//         readLineBlocking(p1);
//         Serial.print("請再輸入一次新密碼: ");
//         String p2;
//         readLineBlocking(p2);
//         if (p1 == p2) {
//           currentUser->password = p1;
//           Serial.println("更新成功");
//           playSuccessFeedback();
//         } else {
//           Serial.println("更新失敗：兩次輸入不一致。");
//           playErrorFeedback();
//         }
//       }
//       else if (command.startsWith("DEL")) {
//         // 找到 currentUser 在陣列的索引
//         int idx = findUserById(currentUser->id);
//         if (idx < 0) {
//           Serial.println("移除失敗：找不到使用者。");
//           playErrorFeedback();
//         } else if (userList[idx].isAdmin) {
//           Serial.println("移除失敗：管理員不可自刪。");
//           playErrorFeedback();
//         } else {
//           for (int i = idx; i + 1 < userCount; ++i) userList[i] = userList[i + 1];
//           userCount--;
//           Serial.println("移除成功");
//           playSuccessFeedback();
//         }
//       }
//       else {
//         Serial.println("錯誤：未知的指令。");
//         playErrorFeedback();
//       }
//     }

//     // 每次使用完授權功能自動登出
//     logout();

//     // 清除輸入旗標
//     serialInputCompleted = false;
//     inputBuffer = "";
//   }
// }

// --- 輔助函式 (Helper Functions) ---

/**
 * 根據 ID 尋找使用者
 * @return 找到則回傳 index，找不到則 -1
 */
int findUserById(String id) {
  for (int i = 0; i < userCount; ++i) {
    if (userList[i].id == id) return i;
  }
  return -1;
}

/**
 * 檢查序列埠是否有輸入 (處理 Enter 鍵)
 */
void checkSerialInput() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (inputBuffer.length() > 0) {
        serialInputCompleted = true;
      }
    } else {
      inputBuffer += c;
    }
  }
}

/**
 * 登出函式 (重置狀態)
 */
void logout() {
  Serial.println("---------------------");
  Serial.println("已自動登出。請刷卡...");
  currentUser = NULL;           // 清除目前使用者
  currentState = STATE_IDLE;    // 回到 IDLE 狀態
  serialInputCompleted = false; // 清除輸入旗標
  inputBuffer = "";             // 清除緩衝區
}

/**
 * 顯示功能選單
 */
void printMenu() {
  Serial.println("--- 功能選單 ---");
  if (currentUser->isAdmin) {
    Serial.println("ADD - 新增卡片");
    Serial.println("REMOVE X - 刪除卡片 (X為編號)");
    Serial.println("LIST - 列出所有卡片");
    Serial.println("EDITADMIN X - 變更管理員 (X為編號)");
  } else {
    Serial.println("UPDATE - 更新密碼");
    Serial.println("DEL - 刪除本卡");
  }
  Serial.println("請輸入指令：");
}

/**
 * LIST 功能：印出所有使用者
 */
void listAllUsers() {
  for (int i = 0; i < userCount; ++i) {
    Serial.print(i + 1);
    Serial.print(". ");
    Serial.print(userList[i].id);
    Serial.print(" ");
    Serial.print(userList[i].password);
    if (userList[i].isAdmin) Serial.print(" admin");
    else Serial.print(" member");
    Serial.println();
  }
}

// --- 反饋函式 (Feedback Functions) ---

/**
 * 錯誤反饋 (紅燈兩次、蜂鳴器兩次)
 */
void playErrorFeedback() {
  for (int i = 0; i < 2; i++) {
    digitalWrite(RED_LED_PIN, HIGH);
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(BUZZER_PIN, LOW);
    delay(200);
  }
}

/**
 * 成功反饋 (綠燈一次、蜂鳴器一次)
 */
void playSuccessFeedback() {
  digitalWrite(GREEN_LED_PIN, HIGH);
  digitalWrite(BUZZER_PIN, HIGH);
  delay(500);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);
}
