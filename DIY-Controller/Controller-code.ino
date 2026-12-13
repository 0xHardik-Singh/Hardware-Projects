\#include <Arduino.h>

\#include <BLEDevice.h>

\#include <BLEServer.h>

\#include <BLEUtils.h>

\#include <BLEHIDDevice.h>

\#include <BLESecurity.h>

\#include <esp\_bt.h>



constexpr int pinUD     = 0;

constexpr int pinLR     = 1;

constexpr int pinUp     = 3;

constexpr int pinDown   = 4;

constexpr int pinLeft   = 6;

constexpr int pinRight  = 7;

constexpr int pinJoyBtn = 10;

constexpr int pinL1     = 5;

constexpr int pinR1     = 20;

constexpr int pinEsc    = 21;



constexpr bool reverseUD = false;

constexpr bool reverseLR = false;



constexpr int btnPins\[8] = {

&#x20; pinUp, pinDown, pinLeft, pinRight, pinJoyBtn, pinL1, pinR1, pinEsc

};



constexpr uint8\_t KEY\_W      = 0x1A;

constexpr uint8\_t KEY\_S      = 0x16;

constexpr uint8\_t KEY\_A      = 0x04;

constexpr uint8\_t KEY\_D      = 0x07;

constexpr uint8\_t KEY\_J      = 0x0D;

constexpr uint8\_t KEY\_K      = 0x0E;

constexpr uint8\_t KEY\_Q      = 0x14;

constexpr uint8\_t KEY\_E      = 0x08;

constexpr uint8\_t KEY\_SPACE  = 0x2C;

constexpr uint8\_t KEY\_ENTER  = 0x28;

constexpr uint8\_t KEY\_ESC    = 0x29;

constexpr uint8\_t MOD\_LSHIFT = 0x02;



static const uint8\_t HID\_REPORT\_MAP\[] = {

&#x20; 0x05, 0x01,

&#x20; 0x09, 0x06,

&#x20; 0xA1, 0x01,

&#x20; 0x85, 0x01,

&#x20; 0x05, 0x07,

&#x20; 0x19, 0xE0,

&#x20; 0x29, 0xE7,

&#x20; 0x15, 0x00,

&#x20; 0x25, 0x01,

&#x20; 0x75, 0x01,

&#x20; 0x95, 0x08,

&#x20; 0x81, 0x02,

&#x20; 0x95, 0x01,

&#x20; 0x75, 0x08,

&#x20; 0x81, 0x01,

&#x20; 0x95, 0x05,

&#x20; 0x75, 0x01,

&#x20; 0x05, 0x08,

&#x20; 0x19, 0x01,

&#x20; 0x29, 0x05,

&#x20; 0x91, 0x02,

&#x20; 0x95, 0x01,

&#x20; 0x75, 0x03,

&#x20; 0x91, 0x01,

&#x20; 0x95, 0x06,

&#x20; 0x75, 0x08,

&#x20; 0x15, 0x00,

&#x20; 0x25, 0x65,

&#x20; 0x05, 0x07,

&#x20; 0x19, 0x00,

&#x20; 0x29, 0x65,

&#x20; 0x81, 0x00,

&#x20; 0xC0

};



BLEHIDDevice\* hid = nullptr;

BLECharacteristic\* inputKeyboard = nullptr;



volatile bool bleConnected = false;

volatile bool shouldAdvertise = false;

volatile uint32\_t connectedAt = 0;

bool wasConnected = false;



uint8\_t lastKbReport\[8] = {0};

bool raw\[8] = {}, stable\[8] = {};

uint32\_t changed\[8] = {};



int centerUD = 2048, filteredUD = 2048, dirUD = 0;

int centerLR = 2048, filteredLR = 2048, dirLR = 0;



class ServerCallbacks : public BLEServerCallbacks {

&#x20; void onConnect(BLEServer\* pServer) override {

&#x20;   bleConnected = true;

&#x20;   connectedAt = millis();

&#x20; }

&#x20; void onDisconnect(BLEServer\* pServer) override {

&#x20;   bleConnected = false;

&#x20;   shouldAdvertise = true;

&#x20; }

};



void sendKbReport(const uint8\_t report\[8]) {

&#x20; if (!bleConnected || !inputKeyboard) return;

&#x20; memcpy(lastKbReport, report, 8);

&#x20; inputKeyboard->setValue(lastKbReport, 8);

&#x20; inputKeyboard->notify();

}



void setup() {

&#x20; analogReadResolution(12);

&#x20; pinMode(pinUD, INPUT);

&#x20; pinMode(pinLR, INPUT);

&#x20; for (int pin : btnPins) pinMode(pin, INPUT\_PULLUP);

&#x20; delay(100);



&#x20; long sumUD = 0, sumLR = 0;

&#x20; for (int i = 0; i < 32; ++i) {

&#x20;   sumUD += analogRead(pinUD);

&#x20;   sumLR += analogRead(pinLR);

&#x20;   delay(2);

&#x20; }

&#x20; filteredUD = centerUD = sumUD / 32;

&#x20; filteredLR = centerLR = sumLR / 32;



&#x20; BLEDevice::init("GTA-NFS KB");



&#x20; esp\_ble\_tx\_power\_set(ESP\_BLE\_PWR\_TYPE\_DEFAULT, ESP\_PWR\_LVL\_P3);

&#x20; esp\_ble\_tx\_power\_set(ESP\_BLE\_PWR\_TYPE\_ADV, ESP\_PWR\_LVL\_P3);

&#x20; esp\_ble\_tx\_power\_set(ESP\_BLE\_PWR\_TYPE\_SCAN, ESP\_PWR\_LVL\_P3);



&#x20; BLESecurity\* security = new BLESecurity();

&#x20; security->setAuthenticationMode(ESP\_LE\_AUTH\_BOND);

&#x20; security->setCapability(ESP\_IO\_CAP\_NONE);

&#x20; security->setInitEncryptionKey(ESP\_BLE\_ENC\_KEY\_MASK | ESP\_BLE\_ID\_KEY\_MASK);



&#x20; BLEServer\* server = BLEDevice::createServer();

&#x20; server->setCallbacks(new ServerCallbacks());



&#x20; hid = new BLEHIDDevice(server);

&#x20; inputKeyboard = hid->inputReport(1);

&#x20; hid->outputReport(1);



&#x20; hid->manufacturer()->setValue("ESP32");

&#x20; hid->pnp(0x02, 0xE502, 0xA111, 0x0210);

&#x20; hid->hidInfo(0x00, 0x01);

&#x20; hid->reportMap((uint8\_t\*)HID\_REPORT\_MAP, sizeof(HID\_REPORT\_MAP));

&#x20; hid->setBatteryLevel(100);

&#x20; hid->startServices();



&#x20; BLEAdvertising\* advertising = BLEDevice::getAdvertising();

&#x20; advertising->setAppearance(0x03C1);

&#x20; advertising->addServiceUUID(hid->hidService()->getUUID());

&#x20; advertising->setScanResponse(true);

&#x20; advertising->setMinPreferred(0x06);

&#x20; advertising->setMaxPreferred(0x12);

&#x20; advertising->start();

}



void loop() {

&#x20; if (shouldAdvertise) {

&#x20;   delay(200);

&#x20;   BLEDevice::startAdvertising();

&#x20;   shouldAdvertise = false;

&#x20; }



&#x20; filteredUD = (3 \* filteredUD + analogRead(pinUD)) / 4;

&#x20; int offsetUD = (filteredUD - centerUD) \* (reverseUD ? -1 : 1);

&#x20; if (offsetUD > 450) dirUD = 1;

&#x20; else if (offsetUD < -450) dirUD = -1;

&#x20; else if ((dirUD == 1 \&\& offsetUD < 260) ||

&#x20;          (dirUD == -1 \&\& offsetUD > -260)) {

&#x20;   dirUD = 0;

&#x20; }



&#x20; filteredLR = (3 \* filteredLR + analogRead(pinLR)) / 4;

&#x20; int offsetLR = (filteredLR - centerLR) \* (reverseLR ? -1 : 1);

&#x20; if (offsetLR > 450) dirLR = 1;

&#x20; else if (offsetLR < -450) dirLR = -1;

&#x20; else if ((dirLR == 1 \&\& offsetLR < 260) ||

&#x20;          (dirLR == -1 \&\& offsetLR > -260)) {

&#x20;   dirLR = 0;

&#x20; }



&#x20; uint32\_t now = millis();

&#x20; for (int i = 0; i < 8; ++i) {

&#x20;   bool pressed = (digitalRead(btnPins\[i]) == LOW);

&#x20;   if (pressed != raw\[i]) {

&#x20;     raw\[i] = pressed;

&#x20;     changed\[i] = now;

&#x20;   }

&#x20;   if (now - changed\[i] >= 15) stable\[i] = raw\[i];

&#x20; }



&#x20; if (!bleConnected) {

&#x20;   wasConnected = false;

&#x20;   delay(10);

&#x20;   return;

&#x20; }



&#x20; if (now - connectedAt < 400) {

&#x20;   delay(10);

&#x20;   return;

&#x20; }



&#x20; if (!wasConnected) {

&#x20;   uint8\_t emptyKb\[8] = {0};

&#x20;   sendKbReport(emptyKb);

&#x20;   wasConnected = true;

&#x20; }



&#x20; uint8\_t kbReport\[8] = {0};

&#x20; if (dirUD < 0) kbReport\[0] |= MOD\_LSHIFT;



&#x20; int slot = 2;

&#x20; if (dirUD > 0 \&\& slot < 8) kbReport\[slot++] = KEY\_J;

&#x20; if (dirLR < 0 \&\& slot < 8) kbReport\[slot++] = KEY\_A;

&#x20; if (dirLR > 0 \&\& slot < 8) kbReport\[slot++] = KEY\_D;

&#x20; if (stable\[0] \&\& slot < 8) kbReport\[slot++] = KEY\_W;

&#x20; if (stable\[1] \&\& slot < 8) kbReport\[slot++] = KEY\_S;

&#x20; if (stable\[2] \&\& slot < 8) kbReport\[slot++] = KEY\_K;

&#x20; if (stable\[3] \&\& slot < 8) kbReport\[slot++] = KEY\_SPACE;

&#x20; if (stable\[4] \&\& slot < 8) kbReport\[slot++] = KEY\_ENTER;

&#x20; if (stable\[5] \&\& slot < 8) kbReport\[slot++] = KEY\_Q;

&#x20; if (stable\[6] \&\& slot < 8) kbReport\[slot++] = KEY\_E;

&#x20; if (stable\[7] \&\& slot < 8) kbReport\[slot++] = KEY\_ESC;



&#x20; if (memcmp(kbReport, lastKbReport, 8) != 0) {

&#x20;   sendKbReport(kbReport);

&#x20; }



&#x20; delay(5);

}

