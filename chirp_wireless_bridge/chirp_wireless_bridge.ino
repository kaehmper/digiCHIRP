/*
 * CHIRP Wireless Bridge for ESP8266-01
 *
 * Turns an ESP-01 into a transparent Wi-Fi TCP-to-Hardware-Serial bridge.
 * Allows it to act as a wireless CHIRP programming cable.
 *
 * Instructions:
 * 1. Power the ESP-01 and connect its TX/RX pins to the radio's programming pins
 *    (with appropriate level shifting if necessary).
 * 2. Connect your computer to the Wi-Fi network:
 *    SSID: CHIRP-Wireless
 *    Password: chirp-admin
 * 3. Use a virtual COM port tool to map a local COM port to the ESP-01's IP and port (192.168.4.1:23).
 *    Examples:
 *    - Linux: sudo socat pty,link=/dev/ttyV0,raw,echo=0 tcp:192.168.4.1:23
 *    - Windows: Use HW VSP3 (Hardware Virtual Serial Port) or similar tools
 *      mapping to IP 192.168.4.1, Port 23.
 * 4. Open CHIRP, select the virtual COM port (e.g., /dev/ttyV0 or COMx),
 *    and proceed with read/write operations for your radio.
 */

#include <ESP8266WiFi.h>

const char* ssid = "CHIRP-Wireless";
const char* password = "chirp-admin";
const int port = 23;

WiFiServer server(port);
WiFiClient activeClient;

const int LED_PIN = 2; // GPIO2 on ESP-01 is the built-in LED (Active-LOW)

void setup() {
  // Delay for 2 seconds to let the ESP8266 74880 baud bootloader garbage finish transmitting.
  // This prevents the bootloader serial output from reaching the connected radio and confusing it.
  delay(2000);

  // Initialize Hardware Serial at 9600 baud, 8-N-1 (standard for Baofeng and many other radios)
  Serial.begin(9600, SERIAL_8N1);

  // Ensure absolutely no unexpected system logs interfere with CHIRP serial communication
  Serial.setDebugOutput(false);

  // Setup LED pin for diagnostics (Active-LOW)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED OFF initially (no client)

  // Configure Access Point (AP Mode)
  IPAddress apIP(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIP, gateway, subnet);
  WiFi.softAP(ssid, password);

  // Start TCP Server
  server.begin();
}

void loop() {
  // 1. Handle New Incoming Connections
  if (server.hasClient()) {
    if (!activeClient || !activeClient.connected()) {
      if (activeClient) {
        activeClient.stop();
      }
      activeClient = server.available();

      // Strict Timing Constraint: Disable Nagle's algorithm.
      // CHIRP relies on precise timing and will fail if the TCP stack buffers small packets.
      activeClient.setNoDelay(true);

      // Diagnostics: Turn LED ON (Active-LOW) to indicate active connection
      digitalWrite(LED_PIN, LOW);
    } else {
      // Limit to 1 active client, immediately reject/drop others
      WiFiClient extraClient = server.available();
      extraClient.stop();
    }
  }

  // 2. Handle Client Disconnect
  if (activeClient && !activeClient.connected()) {
    activeClient.stop();
    // Diagnostics: Turn LED OFF (Active-LOW) to indicate no client
    digitalWrite(LED_PIN, HIGH);
  }

  // 3. Bridge Logic: Wi-Fi TCP to Hardware Serial
  if (activeClient && activeClient.connected() && activeClient.available()) {
    uint8_t buffer[1024];
    size_t tcpBytes = activeClient.available();
    size_t bytesToRead = (tcpBytes > sizeof(buffer)) ? sizeof(buffer) : tcpBytes;

    // Block read available bytes from TCP
    size_t bytesRead = activeClient.read(buffer, bytesToRead);

    // Write directly to Serial
    if (bytesRead > 0) {
      Serial.write(buffer, bytesRead);
    }
  }

  // 4. Bridge Logic: Hardware Serial to Wi-Fi TCP
  if (Serial.available()) {
    uint8_t buffer[1024];
    size_t bytesRead = 0;

    // Block read available bytes from Serial (non-blocking approach up to buffer size)
    while (bytesRead < sizeof(buffer) && Serial.available() > 0) {
      buffer[bytesRead++] = Serial.read();
    }

    // Write directly to TCP client
    if (bytesRead > 0 && activeClient && activeClient.connected()) {
      activeClient.write(buffer, bytesRead);
    }
  }
}
