// Pro Micro hardware serial: TX = pin 1 (TX0), RX = pin 0 (RX1)
HardwareSerial &printer = Serial1;

const byte TEST_BUTTON_PIN = 9;
const unsigned long DEBOUNCE_MS = 50;

const byte ESC = 0x1B;
const byte GS = 0x1D;
const byte DC2 = 0x12;
const byte DLE = 0x10;
const byte EOT = 0x04;

byte lastButtonState = HIGH;
unsigned long lastButtonChange = 0;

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
  pinMode(TEST_BUTTON_PIN, INPUT_PULLUP);

  printer.begin(9600);
  Serial.begin(9600);

  delay(1000);

  // put your setup code here, to run once:
  resetPrinter();
  setSwedishCharacterSet();
}

void loop()
{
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
      //testSampleOrder();
      testFeed();
    }
  }
}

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
