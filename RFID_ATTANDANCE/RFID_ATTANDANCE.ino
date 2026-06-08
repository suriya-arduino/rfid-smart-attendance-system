#include <ESP8266WiFi.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <ESP8266HTTPClient.h>

// RFID Pins
#define RST_PIN D1  // GPIO5
#define SS_PIN  D2  // GPIO4
MFRC522 rfid(SS_PIN, RST_PIN);

// I2C LCD Display (address 0x27)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Trigger Button & Buzzer
#define TRIGGER_PIN D3  // GPIO0
#define BUZZER_PIN  D8  // GPIO15

// WiFi credentials
const char* ssid = "ESP";
const char* password = "12345678";

// Google Apps Script Web App URL
const String scriptURL = "script url paste here";

// Time setup
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 19800, 60000);  // IST offset +5:30

String lastUID = "";
String lastMarkedDate = "";

void setup() {
  Serial.begin(115200);
  Wire.begin(D3, D4);
  lcd.begin(16, 2);
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(TRIGGER_PIN, INPUT_PULLUP);

  WiFi.begin(ssid, password);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500);
    Serial.print(".");
    retry++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    lcd.clear();
    lcd.print("WiFi Connected");
    delay(1000);
    lcd.clear();
    lcd.print("place your card");
    Serial.println("✅ WiFi Connected");
    Serial.println("Place your card");
  } else {
    lcd.clear();
    lcd.print("WiFi Failed");
    Serial.println("❌ WiFi Failed");
  }

  SPI.begin();
  rfid.PCD_Init();
  timeClient.begin();
  timeClient.update();
}

void loop() {
  timeClient.update();
  String currentDate = getFormattedDate();

  if (digitalRead(TRIGGER_PIN) == LOW) {
    sendDayCompleteToGoogleSheet(currentDate, "System");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Day Reset Done");
    delay(2000);
    lcd.clear();
    Serial.println("🟡 Day completed");
    lastUID = "";
    lastMarkedDate = "";
    delay(2000);
    return;
  }

  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  Serial.println("UID: " + uid);

  String date = getFormattedDate();
  String time = timeClient.getFormattedTime();

  if (uid == lastUID && date == lastMarkedDate) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Already Marked");
    delay(1500);
    lcd.clear();
    lcd.print("place your card");
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    return;
  }

  lastUID = uid;
  lastMarkedDate = date;

  String name = getNameFromUID(uid);
  String year = getYearFromUID(uid);
  String college = "your college name";

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Welcome:");
  lcd.setCursor(0, 1);
  lcd.print(name);
  delay(3000);
  lcd.clear();
  lcd.print("place your card");

  tone(BUZZER_PIN, 1000, 200);
  sendToGoogleSheet(name, date, time, year, college);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}

String getFormattedDate() {
  time_t rawTime = timeClient.getEpochTime();
  struct tm * timeinfo = localtime(&rawTime);
  char buffer[11];
  sprintf(buffer, "%02d-%02d-%04d", timeinfo->tm_mday, timeinfo->tm_mon + 1, timeinfo->tm_year + 1900);
  return String(buffer);
}

String getNameFromUID(String uid) {
  if (uid == "tag id 1") return "person 1";
  if (uid == "tag id 2") return "person 2";
  return "";
}

String getYearFromUID(String uid) {
  if (uid == "tag id 1") return "3rd Year";
  if (uid == "tag id 2") return "3rd Year";
  return "";
}

String urlEncode(const String& str) {
  String encoded = "";
  char c;
  char code0, code1;
  for (int i = 0; i < str.length(); i++) {
    c = str.charAt(i);
    if (isalnum(c)) {
      encoded += c;
    } else {
      code1 = (c & 0xf) + '0';
      if ((c & 0xf) > 9) code1 = (c & 0xf) - 10 + 'A';
      code0 = ((c >> 4) & 0xf) + '0';
      if (((c >> 4) & 0xf) > 9) code0 = ((c >> 4) & 0xf) - 10 + 'A';
      encoded += '%';
      encoded += code0;
      encoded += code1;
    }
  }
  return encoded;
}

void sendToGoogleSheet(String name, String date, String time, String year, String college) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    name = urlEncode(name);
    date = urlEncode(date);
    time = urlEncode(time);
    year = urlEncode(year);
    college = urlEncode(college);

    String url = scriptURL + "?name=" + name + "&date=" + date + "&time=" + time + "&year=" + year + "&college=" + college;
    Serial.println("Sending to: " + url);

    http.begin(client, url);
    int httpCode = http.GET();
    String response = http.getString();
    Serial.println("✅ Response: " + response);

    http.end();
  } else {
    Serial.println("❌ WiFi not connected");
  }
}

void sendDayCompleteToGoogleSheet(String date, String adminName) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    String url = scriptURL + "?endofday=true&date=" + urlEncode(date) + "&admin=" + urlEncode(adminName);
    Serial.println("📤 Sending Day Complete: " + url);
   

    http.begin(client, url);
    int httpCode = http.GET();
    String response = http.getString();
    Serial.println("📄 Response: " + response);
    http.end();
  }
}