// Pro Micro hardware serial: TX = pin 1 (TX0), RX = pin 0 (RX1)
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <MQTT.h>
#include <LittleFS.h>
#include "config.h"

HardwareSerial &printer = Serial1;

// 1 = home
// 2 = on site
// maybe add state switch
#define LOCATION 1

const char ssid[] = "Wifi 2: electric boogaloo";

#if LOCATION == 1
char password[] = WIFI_PASSWORD;
#elif LOCATION == 2
char password[] = WIFI_PASSWORD_2;
#endif

const byte TEST_BUTTON_PIN = 2;
const unsigned long DEBOUNCE_MS = 50;

const byte ESC = 0x1B;
const byte GS = 0x1D;
const byte DC2 = 0x12;
const byte DLE = 0x10;
const byte EOT = 0x04;

byte lastButtonState = HIGH;
unsigned long lastButtonChange = 0;

WiFiClientSecure net;
MQTTClient mqtt(2048); // must fit the largest receipt plus its topic

const char CLIENT_ID[] = "orderprinter"; // must stay the same for the persistent session
const char ORDER_PREFIX[] = "printer/orders/";

// Status reports waiting to be published from loop(), since the callback can't publish
struct StatusReport
{
  char id[37]; // 36 characters + ending 0
  byte status;
  bool duplicate; // already printed before, so it was skipped
};
const byte MAX_REPORTS = 8;
StatusReport reports[MAX_REPORTS];
byte reportCount = 0;

// Recently printed order IDs, saved to flash so duplicates are skipped after a reboot
const byte MAX_PRINTED = 100;
const char PRINTED_FILE[] = "/printed.bin";
char printedIds[MAX_PRINTED][37]; // 36 characters + ending 0
byte nextSlot = 0;

enum Align : byte
{
  ALIGN_LEFT = 0,
  ALIGN_CENTER = 1,
  ALIGN_RIGHT = 2
};

// Values are the GS ! n byte: upper 4 bits = width, lower 4 bits = height
enum TextSize : byte
{
  SIZE_SMALL = 0x00,
  SIZE_TALL = 0x01,
  SIZE_WIDE = 0x10,
  SIZE_BIG = 0x11
};

void setup()
{
  Serial.begin(9600);
  printer.begin(9600);

  pinMode(TEST_BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);

  delay(1000);

  // put your setup code here, to run once:
  resetPrinter();
  setSwedishCharacterSet();

  LittleFS.begin();
  loadPrintedIds();

  // connect to wifi
  Serial.println("Trying to connect to wifi");
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  
  Serial.println("Connected to wifi");

  NTP.begin("pool.ntp.org"); // TLS needs the correct time to check the certificate
  NTP.waitSet();

  net.setCACert(BROKER_CA_CERT);
  mqtt.begin(MQTT_HOST, 8883, net);
  mqtt.setCleanSession(false);                        // persistent session
  mqtt.setWill("printer/online", "offline", true, 1); // sent by the broker if the Pico drops
  mqtt.onMessageAdvanced(onMessage);
  connectMqtt();
  digitalWrite(LED_BUILTIN, HIGH);
}

void loop()
{
  mqtt.loop();
  if (!mqtt.connected())
    connectMqtt();
  publishReports();

  // put your main code here, to run repeatedly:
  byte buttonState = digitalRead(TEST_BUTTON_PIN);

  if (buttonState != lastButtonState && millis() - lastButtonChange > DEBOUNCE_MS)
  {
    lastButtonChange = millis();
    lastButtonState = buttonState;

    if (buttonState == LOW)
    {
      Serial.println("Button pressed: printing test paper");
      resetPrinter();
      testSampleOrder();
      // testFeed();
    }
  }
}

// Prints the receipt bytes from printer/orders/<id> unchanged; the server builds them
void onMessage(MQTTClient *client, char topic[], char bytes[], int length)
{
  if (strncmp(topic, ORDER_PREFIX, strlen(ORDER_PREFIX)) != 0)
    return;

  const char *id = topic + strlen(ORDER_PREFIX);

  // A retry of an order that already printed: skip printing, but still report back
  if (wasPrinted(id))
  {
    onPrint(id, true);
    return;
  }

  printer.write((const byte *)bytes, length);
  printer.flush(); // wait until all bytes have left the Pico
  rememberPrinted(id);
  onPrint(id, false);
}

// Queues the raw paper sensor status byte for printer/status/<id>; the server interprets it
void onPrint(const char *id, bool duplicate)
{
  if (reportCount >= MAX_REPORTS)
    return; // the server's retry covers dropped reports

  snprintf(reports[reportCount].id, sizeof(reports[reportCount].id), "%s", id);
  reports[reportCount].duplicate = duplicate;
  reports[reportCount].status = duplicate ? 0 : readPrinterStatus(4);
  reportCount++;
}

void loadPrintedIds()
{
  File f = LittleFS.open(PRINTED_FILE, "r");
  if (!f)
    return; // first boot, nothing saved yet

  // Ignore a file saved with a different MAX_PRINTED
  if (f.size() == sizeof(printedIds) + 1)
  {
    f.read((byte *)printedIds, sizeof(printedIds));
    f.read(&nextSlot, 1);
    if (nextSlot >= MAX_PRINTED)
      nextSlot = 0;
  }
  f.close();
}

void savePrintedIds()
{
  File f = LittleFS.open(PRINTED_FILE, "w");
  if (!f)
    return;
  f.write((const byte *)printedIds, sizeof(printedIds));
  f.write(&nextSlot, 1);
  f.close();
}

bool wasPrinted(const char *id)
{
  for (byte i = 0; i < MAX_PRINTED; i++)
  {
    if (strcmp(printedIds[i], id) == 0)
      return true;
  }
  return false;
}

// Replaces the oldest ID when the list is full
void rememberPrinted(const char *id)
{
  snprintf(printedIds[nextSlot], sizeof(printedIds[nextSlot]), "%s", id);
  nextSlot = (nextSlot + 1) % MAX_PRINTED;
  savePrintedIds();
}

void connectMqtt()
{
  Serial.print("Connecting to MQTT");
  while (!mqtt.connect(CLIENT_ID, MQTT_USER, MQTT_PASSWORD))
  {
    Serial.print(".");
    delay(2000);
  }
  Serial.println(" connected");

  mqtt.subscribe("printer/orders/#", 1);
  mqtt.publish("printer/online", "online", true, 1); // retained
}

// Publishes each status byte as two hex characters, e.g. "12", "00" if the printer didn't answer,
// or "DUP" if the order had already been printed
void publishReports()
{
  for (byte i = 0; i < reportCount; i++)
  {
    char topic[64];
    char payload[4];
    snprintf(topic, sizeof(topic), "printer/status/%s", reports[i].id);
    if (reports[i].duplicate)
      snprintf(payload, sizeof(payload), "DUP");
    else
      snprintf(payload, sizeof(payload), "%02X", reports[i].status);
    mqtt.publish(topic, payload, false, 1);
  }
  reportCount = 0;
}

// Old stuff
void setSwedishCharacterSet()
{
  const byte cmd[] = {ESC, 'R', 5};
  sendCommand(cmd, sizeof(cmd));
}

void sendCommand(const byte *bytes, size_t length)
{
  printer.write(bytes, length);
}

void resetPrinter()
{
  const byte cmd[] = {ESC, '@'}; // ESC @  Initialize printer
  sendCommand(cmd, sizeof(cmd));
}

void printTestPaper()
{
  const byte cmd[] = {DC2, 'T'}; // DC2 T  Printing test paper
  sendCommand(cmd, sizeof(cmd));
}

void setAlign(Align align)
{
  const byte cmd[] = {ESC, 'a', align}; // ESC a n
  sendCommand(cmd, sizeof(cmd));
}

void setUnderline(bool on)
{
  const byte cmd[] = {ESC, '-', on}; // ESC - n
  sendCommand(cmd, sizeof(cmd));
}

void setTextSize(TextSize size)
{
  const byte cmd[] = {GS, '!', size}; // GS ! n  Select character size
  sendCommand(cmd, sizeof(cmd));
}

void feedLines(byte n)
{
  for (byte i = 0; i < n; i++)
    printer.write('\n'); // LF  Print and line feed
}

// Returns the status byte for n = 1..4, or 0 if the printer doesn't answer within 500 ms
byte readPrinterStatus(byte n)
{
  // Drop old bytes so a late reply isn't mistaken for this one
  while (printer.available())
    printer.read();

  const byte cmd[] = {DLE, EOT, n}; // DLE EOT n  Real-time transmission status
  sendCommand(cmd, sizeof(cmd));

  unsigned long start = millis();
  while (millis() - start < 500)
  {
    if (printer.available())
      return printer.read();
  }

  return 0;
}

// Prints all four status bytes to the Serial Monitor
void printPrinterStatus()
{
  for (byte n = 1; n <= 4; n++)
  {
    byte status = readPrinterStatus(n);

    Serial.print("Status ");
    Serial.print(n);
    Serial.print(": ");
    if (status == 0)
    {
      Serial.println("no response");
      continue;
    }
    Serial.print("0x");
    if (status < 16)
      Serial.print("0");
    Serial.println(status, HEX);
  }
}

void testSampleOrder()
{
  /*
  å	\x86
  ä	\x84
  ö	\x94
  Å	\x8F
  Ä	\x8E
  Ö \x99
  */

  // Title
  setTextSize(SIZE_BIG);
  setAlign(ALIGN_CENTER);
  printer.println("ORDER #000");

  // Normal text
  setTextSize(SIZE_TALL);
  setAlign(ALIGN_LEFT);
  printer.print("Namn:      ");
  printer.println("William");

  printer.print("F\x94rem\x86l:   ");
  printer.println("Kopp");

  printer.print("F\x84rg:      ");
  printer.println("R\x94"
                  "d");

  printer.print("Storlek:   ");
  printer.println("Stor");

  feedLines(5);
}
