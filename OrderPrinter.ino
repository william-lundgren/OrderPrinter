// Pro Micro hardware serial: TX = pin 1 (TX0), RX = pin 0 (RX1)
HardwareSerial &printer = Serial1;

const byte TEST_BUTTON_PIN = 9;
const unsigned long DEBOUNCE_MS = 50;

const byte ESC = 0x1B;
const byte GS  = 0x1D;
const byte DC2 = 0x12;
const byte DLE = 0x10;
const byte EOT = 0x04;

byte lastButtonState = HIGH;
unsigned long lastButtonChange = 0;

enum Align : byte { ALIGN_LEFT = 0, ALIGN_CENTER = 1, ALIGN_RIGHT = 2 };

void setup() {
  pinMode(TEST_BUTTON_PIN, INPUT_PULLUP);

  printer.begin(9600);
  Serial.begin(9600);

  delay(1000);

  // put your setup code here, to run once:
  resetPrinter();

  delay(2000);

  printTestPaper();

    for (byte n = 1; n <= 4; n++) {
        Serial.print("Status ");
        Serial.print(n);
        Serial.print(": ");

        printer.write(0x10); // DLE
        printer.write(0x04); // EOT
        printer.write(n);

        // Wait for printer response
        unsigned long start = millis();
        bool gotResponse = false;

        while (millis() - start < 500) {
            if (printer.available()) {
                byte response = printer.read();

                Serial.print("0x");
                if (response < 16) Serial.print("0");
                Serial.println(response, HEX);

                gotResponse = true;
                break;
            }
        }

        if (!gotResponse) Serial.println("no response");
    }
}

void loop() {
  // put your main code here, to run repeatedly:
  byte buttonState = digitalRead(TEST_BUTTON_PIN);

  if (buttonState != lastButtonState && millis() - lastButtonChange > DEBOUNCE_MS) {
    lastButtonChange = millis();
    lastButtonState = buttonState;

    if (buttonState == LOW) {
      Serial.println("Button pressed: printing test paper");
      resetPrinter();
      printTestPaper();
    }
  }
}

void sendCommand(const byte *bytes, size_t length) {
  printer.write(bytes, length);
}

void resetPrinter() {
  const byte cmd[] = { ESC, '@' };          // ESC @  Initialize printer
  sendCommand(cmd, sizeof(cmd));
}

void printTestPaper() {
  const byte cmd[] = { DC2, 'T' };          // DC2 T  Printing test paper
  sendCommand(cmd, sizeof(cmd));
}

void setAlign(Align align) {
  const byte cmd[] = { ESC, 'a', align };   // ESC a n
  sendCommand(cmd, sizeof(cmd));
}

void setUnderline(bool on) {
  const byte cmd[] = { ESC, '-', on };      // ESC - n
  sendCommand(cmd, sizeof(cmd));
}

void setTextSize(byte width, byte height) { // 1..8 each
  const byte cmd[] = { GS, '!', (byte)(((width - 1) << 4) | (height - 1)) };  // GS ! n
  sendCommand(cmd, sizeof(cmd));
}

void feedLines(byte n) {
  const byte cmd[] = { ESC, 'd', n };       // ESC d n
  sendCommand(cmd, sizeof(cmd));
}
