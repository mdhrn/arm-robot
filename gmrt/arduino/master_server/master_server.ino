#include <Arduino.h>
#include <NimBLEDevice.h>
#include <ESP32Servo.h>

// --- UUID Definitions ---
// 1. For Web Dashboard (Server)
#define DASHBOARD_SERVICE_UUID   "3694afd1-e95e-4b52-bd3e-281179e638ab"
#define DASHBOARD_CHAR_UUID      "c5e946c7-60d2-4eae-bf72-579b48406f4a"

// 2. For Slave Arm (Client)
#define SLAVE_SERVICE_UUID       "f02342ee-9cbb-4edb-81a0-dc8f7e1c4841"
#define SLAVE_CHAR_UUID          "b7f74543-df7a-43b8-b006-6c6419c6f62e"

// --- Servo ---
const int SERVO_PINS[5] = {15, 2, 4, 16, 17}; 
Servo servos[5];

// --- Client State (for Slave) ---
static NimBLEAdvertisedDevice* advDevice = nullptr;
static bool doConnect = false;
static uint32_t scanTimeMs = 5000;
static bool slaveConnected = false;
NimBLERemoteCharacteristic* pRemoteChar = nullptr;

// --- Server Callback (from Dashboard) ---
class DashboardCallbacks: public NimBLECharacteristicCallbacks {
    // FIXED: Updated onWrite function signature
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
      std::string rxValue = pCharacteristic->getValue();
      if (rxValue.length() > 0) {
        String rxString = String(rxValue.c_str());
        
        char prefix = rxString.charAt(0);
        rxString.remove(0, 2); // Remove "L," or "R,"

        if (prefix == 'L') {
            // Move MASTER Servos
            int strIndex = 0;
            for(int i=0; i<5; i++) {
                 int commaIndex = rxString.indexOf(',', strIndex);
                 if (commaIndex == -1) commaIndex = rxString.length();
                 int angle = rxString.substring(strIndex, commaIndex).toInt();
                 servos[i].write(constrain(angle, 0, 180));
                 strIndex = commaIndex + 1;
            }
        } else if (prefix == 'R') {
            // Send to SLAVE
            if(slaveConnected && pRemoteChar != nullptr) {
                pRemoteChar->writeValue(rxString.c_str(), rxString.length());
            } else {
                Serial.println("Error: Slave not connected!");
            }
        }
      }
    }
};

// --- Client Callbacks (to Slave) ---
class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient* pClient) override {
    Serial.println("Connected to Slave!");
    slaveConnected = true;
  }
  void onDisconnect(NimBLEClient* pClient, int reason) override {
    Serial.printf("Disconnected from Slave, reason = %d\n", reason);
    slaveConnected = false;
    NimBLEDevice::getScan()->start(scanTimeMs, false, true); // Use non-blocking scan
  }
};

// --- Scan Callbacks (for Slave) ---
class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* advertisedDevice) override {
    if (advertisedDevice->isAdvertisingService(NimBLEUUID(SLAVE_SERVICE_UUID))) { 
      Serial.println("Found target Slave device!");
      NimBLEDevice::getScan()->stop();
      advDevice = new NimBLEAdvertisedDevice(*advertisedDevice); // Make a copy of the device
      doConnect = true;
    }
  }
};

ClientCallbacks clientCallbacks;
ScanCallbacks scanCallbacks;

// --- Slave Connection Function ---
bool connectToSlave() {
  NimBLEClient* pClient = NimBLEDevice::createClient();
  pClient->setClientCallbacks(&clientCallbacks, false);

  if (!pClient->connect(advDevice)) {
    Serial.println("Failed to connect to Slave.");
    NimBLEDevice::deleteClient(pClient);
    return false;
  }

  Serial.println("Connected to slave, discovering services...");
  NimBLERemoteService* pService = pClient->getService(SLAVE_SERVICE_UUID);
  if (pService == nullptr) {
    Serial.println("Slave Service not found.");
    pClient->disconnect();
    return false;
  }

  pRemoteChar = pService->getCharacteristic(SLAVE_CHAR_UUID);
  if (pRemoteChar == nullptr) {
    Serial.println("Slave Characteristic not found.");
    pClient->disconnect();
    return false;
  }
  
  slaveConnected = true;
  Serial.println("Successfully linked to Slave Arm.");
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.println("Starting Master Arm (NimBLE Dual Mode)...");

  // Setup Servos
  for(int i=0; i<5; i++) {
      servos[i].setPeriodHertz(50);
      servos[i].attach(SERVO_PINS[i], 500, 2400);
      servos[i].write(90); 
  }

  NimBLEDevice::init("ESP32_MASTER_ARM");
  NimBLEDevice::setPower(3);

  // 1. Setup CLIENT (to find Slave)
  NimBLEScan* pScan = NimBLEDevice::getScan();
  pScan->setScanCallbacks(&scanCallbacks, false);
  pScan->setActiveScan(true);
  pScan->start(scanTimeMs, false, true); // Start scanning

  // 2. Setup SERVER (for Dashboard)
  NimBLEServer *pServer = NimBLEDevice::createServer();
  NimBLEService *pService = pServer->createService(DASHBOARD_SERVICE_UUID);
  NimBLECharacteristic *pCharacteristic = pService->createCharacteristic(
                                          DASHBOARD_CHAR_UUID,
                                          NIMBLE_PROPERTY::READ |
                                          NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::NOTIFY
                                        );
  pCharacteristic->setCallbacks(new DashboardCallbacks());
  pService->start();
  
  NimBLEAdvertising *pAdvertising = NimBLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(DASHBOARD_SERVICE_UUID);
  // FIXED: Removed deprecated setScanResponse(true)
  pAdvertising->start();
  
  Serial.println("Master Ready. Advertising for Dashboard...");
}

void loop() {
  if (doConnect) {
    doConnect = false;
    if (!connectToSlave()) {
      Serial.println("Retrying connection to slave...");
      NimBLEDevice::getScan()->start(scanTimeMs, false, true); // Use non-blocking scan
    }
  }
  delay(100);
}
