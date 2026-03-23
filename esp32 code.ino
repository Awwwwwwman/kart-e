/*
 * ESP32 Grid Navigator Robot - PID ENCODER + BLE Edition
 * Hardware: ESP32-WROOM, Cytron MDD20A, 2x DC Motors w/ Encoders, HC-SR04
 * Communication: Bluetooth Low Energy (BLE) Server
 */
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <math.h>

// =========================================================
// 1. BLE CONFIGURATION
// =========================================================
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

BLEServer* pServer = NULL;
BLECharacteristic* pCharacteristic = NULL;
bool deviceConnected = false;
bool oldDeviceConnected = false;

bool newCommandReceived = false;
int targetX = 0;
int targetY = 0;
bool emergencyStop = false;

// Calibration Test Variables
bool manualMoveReceived = false;
int manualMoveCells = 0;
bool manualTurnReceived = false;
int manualTurnAngle = 0;

// =========================================================
// 2. HARDWARE PIN DEFINITIONS
// =========================================================

// Cytron MDD20A Left Motor
const int PWM_L = 25; 
const int DIR_L = 26; 

// Cytron MDD20A Right Motor
const int PWM_R = 27; 
const int DIR_R = 33; 

// --- NEW: ENCODER PINS ---
const int ENC_L_A = 13;
const int ENC_L_B = 14;
const int ENC_R_A = 34; // Note: Pin 34 is input-only
const int ENC_R_B = 12; 

volatile long leftTicks = 0;
volatile long rightTicks = 0;

const int TRIG_PIN = 32;
const int ECHO_PIN = 35;

const int freq       = 5000; // 5kHz is ideal for DC Motors
const int pwmChannelL = 0;
const int pwmChannelR = 1;
const int resolution  = 8;

// =========================================================
// 3. ENCODER & PID CALIBRATION SETTINGS
// =========================================================

const int   GRID_COLS       = 4;
const int   GRID_ROWS       = 14;
const float GRID_SIZE_METERS = 1.0;

long TICKS_PER_METER    = 1000; 

long TICKS_PER_90DEG_L  = 803; 
long TICKS_PER_90DEG_R  = 808; 

float Kp = 7.0; 

int BASE_SPEED_L = 140; 
int BASE_SPEED_R = 230; 

int TURN_SPEED_L = 162; 
int TURN_SPEED_R = 196; 

// --- NEW: ALIGNMENT DRIFT COMPENSATION ---
// If robot drifts RIGHT physically: Set > 1.0 (e.g., 1.02, 1.05)
// If robot drifts LEFT physically: Set < 1.0 (e.g., 0.98, 0.95)
float DRIFT_COMPENSATION = 1.0065; 

const int OBSTACLE_LIMIT = 20;

// =========================================================
// 4. 4x14 GRID MAP
// =========================================================
// FIX: Row order is now BOTTOM-to-TOP so that Y=0 matches
// the bottom-left origin used by the web app and real environment.
// Y=0 (robot start) is the LAST row in this array.
// =========================================================

const uint8_t GRID_MAP[GRID_ROWS][GRID_COLS] = {
  /* Y=13 */ {0,0,0,0},
  /* Y=12 */ {0,0,0,0},
  /* Y=11 */ {0,1,1,0},
  /* Y=10 */ {0,1,1,0},
  /* Y=9  */ {0,0,0,0},
  /* Y=8  */ {0,0,0,0},
  /* Y=7  */ {0,1,1,0},
  /* Y=6  */ {0,1,1,0},
  /* Y=5  */ {0,0,0,0},
  /* Y=4  */ {0,0,0,0},
  /* Y=3  */ {0,1,1,0},
  /* Y=2  */ {0,1,1,0},
  /* Y=1  */ {0,0,0,0},
  /* Y=0  */ {0,0,0,0},
};

// FIX: Helper macro to look up the grid map using bottom-left Y=0 coordinates.
// Flips the Y-axis so logical Y=0 reads from the last row of the array.
#define GRID_CELL(y, x) GRID_MAP[(GRID_ROWS - 1 - (y))][(x)]

// =========================================================
// 5. BFS PATHFINDING STRUCTURES
// =========================================================

struct Cell { int x, y; };
#define MAX_PATH 400
#define MAX_QUEUE 400

Cell bfsPath[MAX_PATH];
int  bfsPathLen = 0;

Cell  bfsParent[GRID_ROWS][GRID_COLS];
bool  bfsVisited[GRID_ROWS][GRID_COLS];

const int DIR_DX[4] = { 1,  0, -1,  0 };
const int DIR_DY[4] = { 0,  1,  0, -1 };
const int DIR_HEADING[4] = { 0, 90, 180, 270 };

// Function Prototypes
void executePathBFS();
void turnToCardinal(int targetDeg);
bool driveOneCell();
long getDistance();
void stopMotors();

bool runBFS(int sx, int sy, int tx, int ty) {
  for (int r = 0; r < GRID_ROWS; r++)
    for (int c = 0; c < GRID_COLS; c++) {
      bfsVisited[r][c] = false;
      bfsParent[r][c]  = {-1, -1};
    }

  Cell queue[MAX_QUEUE];
  int  qHead = 0, qTail = 0;

  queue[qTail++] = {sx, sy};
  bfsVisited[sy][sx] = true;
  bool found = false;

  while (qHead < qTail) {
    Cell cur = queue[qHead++];
    if (cur.x == tx && cur.y == ty) {
      found = true;
      break;
    }
    for (int d = 0; d < 4; d++) {
      int nx = cur.x + DIR_DX[d];
      int ny = cur.y + DIR_DY[d];

      if (nx < 0 || nx >= GRID_COLS || ny < 0 || ny >= GRID_ROWS) continue;
      // FIX: Use GRID_CELL() macro instead of GRID_MAP[ny][nx]
      // so obstacle lookups respect the bottom-left Y=0 coordinate system.
      if (GRID_CELL(ny, nx) == 1) continue;
      if (bfsVisited[ny][nx]) continue;

      bfsVisited[ny][nx] = true;
      bfsParent[ny][nx]  = cur;
      queue[qTail++]     = {nx, ny};

      if (qTail >= MAX_QUEUE) return false;
    }
  }

  if (!found) return false;

  Cell temp[MAX_PATH];
  int  tempLen = 0;
  Cell cur = {tx, ty};
  while (!(cur.x == sx && cur.y == sy)) {
    temp[tempLen++] = cur;
    cur = bfsParent[cur.y][cur.x];
    if (tempLen >= MAX_PATH) break;
  }
  temp[tempLen++] = {sx, sy}; 

  bfsPathLen = 0;
  for (int i = tempLen - 1; i >= 0; i--)
    bfsPath[bfsPathLen++] = temp[i];

  return true;
}

// =========================================================
// 6. HARDWARE INTERRUPTS (ENCODERS)
// =========================================================

void IRAM_ATTR leftEncoderISR() {
  if (digitalRead(ENC_L_B) == LOW) leftTicks++; else leftTicks--; 
}

void IRAM_ATTR rightEncoderISR() {
  if (digitalRead(ENC_R_B) == HIGH) rightTicks = rightTicks + 1;
  else rightTicks = rightTicks - 1;
}

// =========================================================
// 7. ROBOT STATE & BLE CALLBACKS
// =========================================================

int   currentX       = 0;
int   currentY       = 0;
int   currentHeading = 90;

class MyServerCallbacks: public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
      deviceConnected = true;
    };
    void onDisconnect(BLEServer* pServer) {
      deviceConnected = false;
    }
};

class MyCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
      String rxValue = pCharacteristic->getValue().c_str();
      if (rxValue.length() > 0) {
        String cmd = rxValue;
        cmd.trim();
        Serial.print("Received Value: ");
        Serial.println(cmd);

        if (cmd == "stop") {
          emergencyStop = true;
          stopMotors();
        } 
        // --- TURN CALIBRATION HANDLER ---
        // Expected Format from Web: "TC,798,821,162,196"
        else if (cmd.startsWith("TC,")) {
          int firstComma  = cmd.indexOf(',');
          int secondComma = cmd.indexOf(',', firstComma + 1);
          int thirdComma  = cmd.indexOf(',', secondComma + 1);
          int fourthComma = cmd.indexOf(',', thirdComma + 1);

          if (secondComma != -1 && thirdComma != -1 && fourthComma != -1) {
            TICKS_PER_90DEG_L = cmd.substring(firstComma + 1, secondComma).toInt();
            TICKS_PER_90DEG_R = cmd.substring(secondComma + 1, thirdComma).toInt();
            TURN_SPEED_L      = cmd.substring(thirdComma + 1, fourthComma).toInt();
            TURN_SPEED_R      = cmd.substring(fourthComma + 1).toInt();

            Serial.println("--- Turn Calibration Updated ---");
            Serial.printf("Ticks L/R: %ld, %ld | Speed L/R: %d, %d\n", 
                          TICKS_PER_90DEG_L, TICKS_PER_90DEG_R, TURN_SPEED_L, TURN_SPEED_R);
          }
          emergencyStop = false;
        }
        else if (cmd.startsWith("M,")) {
          manualMoveCells = cmd.substring(2).toInt();
          manualMoveReceived = true;
          emergencyStop = false;
        } else if (cmd.startsWith("T,")) {
          manualTurnAngle = cmd.substring(2).toInt();
          manualTurnReceived = true;
          emergencyStop = false;
        } else if (cmd.startsWith("DC,")) {
          DRIFT_COMPENSATION = cmd.substring(3).toFloat();
          Serial.print("[CALIBRATION] Drift Multiplier updated to: ");
          Serial.println(DRIFT_COMPENSATION);
          emergencyStop = false;
        } else {
          int commaIndex = cmd.indexOf(',');
          if (commaIndex > 0) {
            targetX = cmd.substring(0, commaIndex).toInt();
            targetY = cmd.substring(commaIndex + 1).toInt();
            emergencyStop = false;
            newCommandReceived = true; 
          }
        }
      }
    }
};

void setup() {
  Serial.begin(115200);

  pinMode(DIR_L, OUTPUT); 
  pinMode(DIR_R, OUTPUT);
  pinMode(TRIG_PIN, OUTPUT); 
  pinMode(ECHO_PIN, INPUT);

  pinMode(ENC_L_A, INPUT_PULLUP);
  pinMode(ENC_L_B, INPUT_PULLUP);
  pinMode(ENC_R_A, INPUT); 
  pinMode(ENC_R_B, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(ENC_L_A), leftEncoderISR, RISING);
  attachInterrupt(digitalPinToInterrupt(ENC_R_A), rightEncoderISR, RISING);

  ledcAttach(PWM_L, freq, resolution);
  ledcAttach(PWM_R, freq, resolution);

  BLEDevice::init("Kart-E"); 
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());
  BLEService *pService = pServer->createService(SERVICE_UUID);
  pCharacteristic = pService->createCharacteristic(
                      CHARACTERISTIC_UUID,
                      BLECharacteristic::PROPERTY_READ   |
                      BLECharacteristic::PROPERTY_WRITE  |
                      BLECharacteristic::PROPERTY_NOTIFY |
                      BLECharacteristic::PROPERTY_INDICATE
                    );
  pCharacteristic->setCallbacks(new MyCallbacks());
  pCharacteristic->addDescriptor(new BLE2902());
  pService->start();
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(false);
  pAdvertising->setMinPreferred(0x0); 
  BLEDevice::startAdvertising();
}

void loop() {
  if (!deviceConnected && oldDeviceConnected) {
      delay(500); 
      pServer->startAdvertising(); 
      oldDeviceConnected = deviceConnected;
  }
  if (deviceConnected && !oldDeviceConnected) {
      oldDeviceConnected = deviceConnected;
  }

  if (manualMoveReceived) {
    manualMoveReceived = false;
    for(int i=0; i<manualMoveCells; i++) {
       if(emergencyStop) break;
       driveOneCell();
    }
    if (deviceConnected && !emergencyStop) {
        pCharacteristic->setValue("DONE");
        pCharacteristic->notify();
    }
  }

  if (manualTurnReceived) {
    manualTurnReceived = false;
    turnToCardinal(currentHeading + manualTurnAngle);
    if (deviceConnected && !emergencyStop) {
        pCharacteristic->setValue("DONE");
        pCharacteristic->notify();
    }
  }

  if (newCommandReceived) {
    newCommandReceived = false;
    if (targetX < 0 || targetX >= GRID_COLS || targetY < 0 || targetY >= GRID_ROWS) return;
    // FIX: Use GRID_CELL() macro for target validation check
    // so it correctly reads obstacle data in bottom-left Y=0 coordinates.
    if (GRID_CELL(targetY, targetX) == 1) return;
    if (runBFS(currentX, currentY, targetX, targetY)) executePathBFS();
  }
}

// =========================================================
// 8. PID PATH EXECUTION (ENCODER BASED)
// =========================================================

void executePathBFS() {
  for (int i = 1; i < bfsPathLen; i++) {
    if (emergencyStop) return;

    int nextX = bfsPath[i].x;
    int nextY = bfsPath[i].y;
    int dx = nextX - currentX;
    int dy = nextY - currentY;
    int requiredHeading = -1;

    if      (dx ==  1 && dy ==  0) requiredHeading = 0;
    else if (dx == -1 && dy ==  0) requiredHeading = 180;
    else if (dx ==  0 && dy ==  1) requiredHeading = 90;
    else if (dx ==  0 && dy == -1) requiredHeading = 270;

    turnToCardinal(requiredHeading);
    delay(300);

    if (!driveOneCell()) return;

    currentX = nextX;
    currentY = nextY;

    if (deviceConnected) {
      String posMsg = "POS:" + String(currentX) + "," + String(currentY) + "," + String(currentHeading);
      pCharacteristic->setValue(posMsg.c_str());
      pCharacteristic->notify();
    }
  }
  
  if (!emergencyStop && currentX == targetX && currentY == targetY) {
    if (deviceConnected) {
      Serial.println("Destination reached. Sending ARRIVED...");
      pCharacteristic->setValue("ARRIVED");
      pCharacteristic->notify();
    }
  }
}

void turnToCardinal(int targetDeg) {
  targetDeg = ((targetDeg % 360) + 360) % 360;
  int diff = targetDeg - currentHeading;

  while (diff <= -180) diff += 360;
  while (diff >   180) diff -= 360;

  if (abs(diff) < 5) return;
  int turns = diff / 90;

  if (turns > 0) { // Spinning Left
    for (int t = 0; t < turns; t++) {
      if(emergencyStop) return;
      leftTicks = 0; rightTicks = 0;
      digitalWrite(DIR_L, LOW);  digitalWrite(DIR_R, HIGH); 
      
      int debugTimer = 0;
      while(abs(leftTicks) < TICKS_PER_90DEG_L || abs(rightTicks) < TICKS_PER_90DEG_L) { 
        if(emergencyStop) break; 
        int sL = (abs(leftTicks) >= TICKS_PER_90DEG_L) ? 0 : TURN_SPEED_L;
        int sR = (abs(rightTicks) >= TICKS_PER_90DEG_L) ? 0 : TURN_SPEED_R;
        ledcWrite(PWM_L, sL); ledcWrite(PWM_R, sR);
        
        if(debugTimer++ % 20 == 0 && deviceConnected) {
          String telemetry = "DEBUG:" + String(sL) + "," + String(sR) + "," + String(leftTicks) + "," + String(rightTicks);
          pCharacteristic->setValue(telemetry.c_str());
          pCharacteristic->notify();
        }
        delay(10); 
      }
      stopMotors(); delay(300);
    }
  } else { // Spinning Right
    int absTurns = abs(turns);
    for (int t = 0; t < absTurns; t++) {
      if(emergencyStop) return;
      leftTicks = 0; rightTicks = 0;
      digitalWrite(DIR_L, HIGH); digitalWrite(DIR_R, LOW); 
      
      int debugTimer = 0;
      while(abs(leftTicks) < TICKS_PER_90DEG_R || abs(rightTicks) < TICKS_PER_90DEG_R) { 
        if(emergencyStop) break; 
        int sL = (abs(leftTicks) >= TICKS_PER_90DEG_R) ? 0 : TURN_SPEED_L;
        int sR = (abs(rightTicks) >= TICKS_PER_90DEG_R) ? 0 : TURN_SPEED_R;
        ledcWrite(PWM_L, sL); ledcWrite(PWM_R, sR);
        
        if (debugTimer++ % 20 == 0 && deviceConnected) {
          String telemetry = "DEBUG:" + String(sL) + "," + String(sR) + "," + String(leftTicks) + "," + String(rightTicks);
          pCharacteristic->setValue(telemetry.c_str());
          pCharacteristic->notify();
        }
        delay(10); 
      }
      stopMotors(); delay(300);
    }
  }
  
  currentHeading = targetDeg;
  if (deviceConnected) {
      String posMsg = "POS:" + String(currentX) + "," + String(currentY) + "," + String(currentHeading);
      pCharacteristic->setValue(posMsg.c_str());
      pCharacteristic->notify();
  }
}

bool driveOneCell() {
  if (getDistance() < OBSTACLE_LIMIT) {
    unsigned long clearSince = 0;
    bool wasClear = false;
    while (true) {
      if (emergencyStop) return false;
      if (getDistance() >= OBSTACLE_LIMIT) {
        if (!wasClear) { clearSince = millis(); wasClear = true; }
        else if (millis() - clearSince >= 2000) break;
      } else { wasClear = false; stopMotors(); }
      delay(100);
    }
  }

  leftTicks = 0; rightTicks = 0;
  digitalWrite(DIR_L, HIGH); digitalWrite(DIR_R, HIGH); 

  int debugTimer = 0;
  while (abs(leftTicks) < TICKS_PER_METER && abs(rightTicks) < TICKS_PER_METER) {
    if (emergencyStop) { stopMotors(); return false; }

    float adjustedLeftTicks = abs(leftTicks) * DRIFT_COMPENSATION;
    float error = adjustedLeftTicks - abs(rightTicks);
    
    int adjustment = (int)(error * Kp);
    
    int speedL = constrain(BASE_SPEED_L - adjustment, 0, 255);
    int speedR = constrain(BASE_SPEED_R + adjustment, 0, 255);

    ledcWrite(PWM_L, speedL);
    ledcWrite(PWM_R, speedR);

    if (debugTimer++ % 20 == 0 && deviceConnected) {
        String telemetry = "DEBUG:" + String(speedL) + "," + String(speedR) + "," + String(leftTicks) + "," + String(rightTicks);
        pCharacteristic->setValue(telemetry.c_str());
        pCharacteristic->notify();
    }

    if (getDistance() < OBSTACLE_LIMIT) {
      stopMotors();
      unsigned long clearSince = 0;
      bool wasClear = false;
      while (true) {
        if (emergencyStop) return false;
        if (getDistance() >= OBSTACLE_LIMIT) {
          if (!wasClear) { clearSince = millis(); wasClear = true; }
          else if (millis() - clearSince >= 1000) break;
        } else { wasClear = false; }
        delay(100);
      }
      digitalWrite(DIR_L, HIGH); digitalWrite(DIR_R, HIGH);
    }
    delay(10);  
  }
  stopMotors();
  return true;
}

long getDistance() {
  digitalWrite(TRIG_PIN, LOW); delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long dur = pulseIn(ECHO_PIN, HIGH, 25000);
  if (dur == 0 || dur < 60) return 999; 
  return (long)(dur * 0.034 / 2);  
}

void stopMotors() {
  ledcWrite(PWM_L, 0);
  ledcWrite(PWM_R, 0);
}
