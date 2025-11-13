#include <Arduino.h>
#include <NimBLEDevice.h>
#include <ESP32Servo.h>

// --- UUID Definitions (Must match Master's Client UUIDs) ---
#define SLAVE_SERVICE_UUID    "f02342ee-9cbb-4edb-81a0-dc8f7e1c4841"
#define SLAVE_CHAR_UUID       "b7f74543-df7a-43b8-b006-6c6419c6f62e"

// --- Servo ---
const int SERVO_PINS[5] = {13, 12, 14, 27, 26}; 
Servo servos[5];

// --- Server Callback (from Master) ---
class SlaveCallbacks: public NimBLECharacteristicCallbacks {
    // FIXED: Updated onWrite function signature
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
      std::string rxValue = pCharacteristic->getValue();
      if (rxValue.length() > 0) {
        String rxString = String(rxValue.c_str());
        Serial.print("RX from Master: "); Serial.println(rxString);

        // Parse string "90,45,120..."
        int strIndex = 0;
        for(int i=0; i<5; i++) {
             int commaIndex = rxString.indexOf(',', strIndex);
             if (commaIndex == -1) commaIndex = rxString.length();
             int angle = rxString.substring(strIndex, commaIndex).toInt();
             servos[i].write(constrain(angle, 0, 180));
             strIndex = commaIndex + 1;
        }
      }
    }
};

void setup() {
  Serial.begin(115200);
  Serial.println("Starting Slave Arm (NimBLE Server)...");

  // Setup Servos
  for(int i=0; i<5; i++) { // Corrected: i.e++ to i++
      servos[i].setPeriodHertz(50);
      servos[i].attach(SERVO_PINS[i], 500, 2400);
      servos[i].write(90); 
  }

  NimBLEDevice::init("ESP32_SLAVE_ARM");
  NimBLEDevice::setPower(3);

  // 1. Setup SERVER (for Master)
  NimBLEServer *pServer = NimBLEDevice::createServer();
  NimBLEService *pService = pServer->createService(SLAVE_SERVICE_UUID);
  NimBLECharacteristic *pCharacteristic = pService->createCharacteristic(
                                          SLAVE_CHAR_UUID,
                                          NIMBLE_PROPERTY::READ |
                                          NIMBLE_PROPERTY::WRITE
                                        );
  pCharacteristic->setCallbacks(new SlaveCallbacks());
  pService->start();
  
  NimBLEAdvertising *pAdvertising = NimBLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SLAVE_SERVICE_UUID);
  // FIXED: Removed deprecated setScanResponse(true)
  pAdvertising->start();
  
  Serial.println("Slave Ready. Advertising for Master...");
}

void loop() {
  delay(1000);
}
