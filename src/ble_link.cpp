#include "ble_link.h"
#include <NimBLEDevice.h>
#include "config.h"

namespace BleLink {

// Nordic UART Service
static const char* UUID_SERVICE = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
static const char* UUID_RX = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";   // app -> clock
static const char* UUID_TX = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";   // clock -> app

static const size_t MAX_LINE = 4096;
static const uint32_t PASSKEY_SHOW_MS = 30000;

static NimBLEServer* server = nullptr;
static NimBLECharacteristic* txChar = nullptr;
static QueueHandle_t lines = nullptr;   // char* allocated with strdup()
static std::string rxBuffer;            // touched only by the NimBLE host task

static volatile bool isConnected = false;
static volatile uint16_t connHandle = 0;
static volatile uint32_t passkeyValue = 0;
static volatile uint32_t passkeyMs = 0;
static volatile bool passkeyActive = false;

class ServerCallbacks : public NimBLEServerCallbacks {
	void onConnect(NimBLEServer*, ble_gap_conn_desc* desc) override {
		connHandle = desc->conn_handle;
		isConnected = true;
	}

	void onDisconnect(NimBLEServer*) override {
		isConnected = false;
		passkeyActive = false;
		rxBuffer.clear();
		NimBLEDevice::startAdvertising();
	}

	uint32_t onPassKeyRequest() override {
		passkeyValue = esp_random() % 1000000;
		passkeyMs = millis();
		passkeyActive = true;
		return passkeyValue;
	}

	void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
		passkeyActive = false;
		if (BLE_USE_PASSKEY && !desc->sec_state.encrypted) {
			NimBLEDevice::getServer()->disconnect(desc->conn_handle);
		}
	}
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
	void onWrite(NimBLECharacteristic* c) override {
		const std::string data = c->getValue();
		for (const char ch : data) {
			if (ch == '\n') {
				if (!rxBuffer.empty()) {
					char* line = strdup(rxBuffer.c_str());
					if (line && xQueueSend(lines, &line, 0) != pdTRUE) free(line);
				}
				rxBuffer.clear();
			} else if (ch != '\r') {
				if (rxBuffer.size() < MAX_LINE) rxBuffer.push_back(ch);
			}
		}
	}
};

void begin() {
	lines = xQueueCreate(8, sizeof(char*));

	NimBLEDevice::init(BLE_DEVICE_NAME);
	NimBLEDevice::setMTU(247);
#if BLE_USE_PASSKEY
	NimBLEDevice::setSecurityAuth(true, true, true);   // bonding, MITM protection, secure connections
	NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
#endif

	server = NimBLEDevice::createServer();
	server->setCallbacks(new ServerCallbacks());

	NimBLEService* service = server->createService(UUID_SERVICE);
	uint32_t rxProps = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR;
#if BLE_USE_PASSKEY
	rxProps |= NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN;
#endif
	NimBLECharacteristic* rxChar = service->createCharacteristic(UUID_RX, rxProps);
	rxChar->setCallbacks(new RxCallbacks());
	txChar = service->createCharacteristic(UUID_TX, NIMBLE_PROPERTY::NOTIFY);
	service->start();

	NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
	adv->addServiceUUID(UUID_SERVICE);
	adv->setScanResponse(true);   // the name goes into the scan response
	adv->start();
}

bool connected() {
	return isConnected;
}

bool receive(String& line) {
	char* raw = nullptr;
	if (!lines || xQueueReceive(lines, &raw, 0) != pdTRUE) return false;
	line = raw;
	free(raw);
	return true;
}

void send(const String& line) {
	if (!isConnected || !txChar) return;
	const String data = line + "\n";
	const uint16_t mtu = server->getPeerMTU(connHandle);
	const size_t chunk = (mtu > 23 ? mtu : 23) - 3;
	for (size_t pos = 0; pos < data.length() && isConnected; pos += chunk) {
		const size_t n = min(chunk, (size_t)data.length() - pos);
		txChar->setValue((const uint8_t*)data.c_str() + pos, n);
		txChar->notify();
		delay(8);   // let the stack drain its buffers
	}
}

bool passkey(uint32_t& key) {
	if (!passkeyActive) return false;
	if (millis() - passkeyMs > PASSKEY_SHOW_MS) {
		passkeyActive = false;
		return false;
	}
	key = passkeyValue;
	return true;
}

}  // namespace BleLink
