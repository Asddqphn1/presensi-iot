#include <SPI.h>
#include <MFRC522.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Keypad.h>
#include <Wire.h> // Library untuk I2C
#include <LiquidCrystal_I2C.h> // Library untuk LCD I2C

// --- Konfigurasi LCD I2C ---
// Alamat I2C umum adalah 0x27 atau 0x3F. Ganti jika berbeda.
// Format: LiquidCrystal_I2C lcd(alamat, kolom, baris);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// --- Konfigurasi Hardware RFID ---
#define SS_PIN 5
#define RST_PIN 22
MFRC522 mfrc522(SS_PIN, RST_PIN);

// --- Konfigurasi Jaringan ---
const char* ssid = "SUKUNSUKUN";      // Ganti dengan nama Wi-Fi Anda
const char* password = "diqqiCEOpt&-+";  // Ganti dengan password Wi-Fi Anda

// --- Konfigurasi Keypad ---
const byte ROWS = 4;
const byte COLS = 4;
char hexaKeys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte rowPins[ROWS] = {12, 14, 27, 26}; 
byte colPins[COLS] = {25, 33, 32, 13}; 
Keypad customKeypad = Keypad(makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS);

// --- Konfigurasi Backend ---
String serverName = "https://api.tif.uin-suska.ac.id/hima-absensi/v1"; // PENTING: Ganti dengan IP Address komputer Anda

// --- Variabel untuk State Machine ---
String uidKartu = "";
String nimInput = "";
bool menungguInputNim = false; // State flag

// --- Forward declaration ---
void kirimData();
bool cekKartuTerdaftar(String uid);
void absensi(String uid);

// --- Fungsi Bantuan untuk Menampilkan Pesan di LCD ---
void tampilPesan(String baris1, String baris2 = "", int jeda = 0) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(baris1);
  if (baris2 != "") {
    lcd.setCursor(0, 1);
    lcd.print(baris2);
  }
  if (jeda > 0) {
    delay(jeda);
  }
}

void setup() {
  Serial.begin(9600);
  SPI.begin();
  mfrc522.PCD_Init();

  Wire.begin(21, 17); // Format: Wire.begin(SDA_PIN, SCL_PIN)

  // Inisialisasi LCD
  lcd.init();
  lcd.backlight();
  tampilPesan("Sistem Start...", "Init...", 1000);

  // Koneksi ke Wi-Fi
  WiFi.begin(ssid, password);
  tampilPesan("Menghubungkan", "ke WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    lcd.print(".");
  }
  
  tampilPesan("WiFi Terhubung!", WiFi.localIP().toString(), 2000);
  tampilPesan("Sistem Siap", "Scan Kartu Anda");
}

void loop() {
  // === STATE 1: MENUNGGU KARTU RFID & MELAKUKAN PENGECEKAN ===
  mfrc522.PCD_Init();
  if (!menungguInputNim) {
    if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      String uidString = "";
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        uidString.concat(mfrc522.uid.uidByte[i] < 0x10 ? "0" : "");
        uidString.concat(String(mfrc522.uid.uidByte[i], HEX));
      }
      uidString.toUpperCase();
      Serial.println(uidString);

      tampilPesan("Kartu Terdeteksi", "Mengecek...");
      
      if (cekKartuTerdaftar(uidString)) {
        absensi(uidString);
        delay(2000); // Jeda agar pesan absensi terbaca di LCD
        tampilPesan("Sistem Siap", "Scan Kartu Anda");
      } else {
        uidKartu = uidString;
        menungguInputNim = true;
        tampilPesan("Input NIM:", "");
        lcd.setCursor(0,1);
        lcd.print("*:Batal #:Kirim");
        delay(1500);
        tampilPesan("Input NIM:", "");
      }
      mfrc522.PICC_HaltA();
      mfrc522.PCD_StopCrypto1();
    }
  } 
  // === STATE 2: MENUNGGU INPUT NIM DARI KEYPAD ===
  else {
    char customKey = customKeypad.getKey();
    if (customKey) {
      if (customKey >= '0' && customKey <= '9' && nimInput.length() < 16) {
        nimInput += customKey;
        lcd.setCursor(nimInput.length() - 1, 1);
        lcd.print(customKey);
      } else if (customKey == 'A') {
        nimInput = "";
        tampilPesan("Input NIM:", "");
      } else if (customKey == 'D') {
        if (nimInput.length() > 0) {
          lcd.setCursor(nimInput.length() - 1, 1);
          lcd.print(" ");
          nimInput = nimInput.substring(0, nimInput.length() - 1);
        }
      } else if (customKey == '#') {
        tampilPesan("Mengirim Data...", "", 1000);
        kirimData();
        nimInput = "";
        uidKartu = "";
        menungguInputNim = false;
        delay(2000); // Jeda agar pesan server terbaca di LCD
        tampilPesan("Sistem Siap", "Scan Kartu Anda");
      } else if (customKey == '*') {
        nimInput = "";
        uidKartu = "";
        menungguInputNim = false;
        tampilPesan("Dibatalkan...", "", 1500);
        tampilPesan("Sistem Siap", "Scan Kartu Anda");
      }
    }
  }
}

bool cekKartuTerdaftar(String uid) {
  if (WiFi.status() != WL_CONNECTED) {
    tampilPesan("WiFi Error", "Cek Koneksi!", 2000);
    return false;
  }
  HTTPClient http;
  String url = serverName + "/rfid/" + uid + "?hanz-key=LRXxRGHjnt8rxxLuLfiGkMRuxtH1HbUQu4YkJtFVA5FcMVFHFJxS"; 
  http.begin(url);
  int httpResponseCode = http.GET();
  http.end();
  return (httpResponseCode == 200);
}

void absensi(String uid){
  if (WiFi.status() != WL_CONNECTED) {
    tampilPesan("WiFi Error", "Cek Koneksi!", 2000);
    return;
  }
  HTTPClient http;
  http.begin(serverName + "/rfid/absensi" + "?hanz-key=LRXxRGHjnt8rxxLuLfiGkMRuxtH1HbUQu4YkJtFVA5FcMVFHFJxS");
  http.addHeader("Content-Type", "application/json");

  String jsonPayload = "{\"rfid_id\":\"" + uid + "\"}";
  int httpResponseCode = http.POST(jsonPayload);
  
  if (httpResponseCode == 200) {
    String response = http.getString();
    // Tampilkan respons dari server di LCD
    tampilPesan("Absensi Sukses!"); 

  }else if(httpResponseCode == 400){
    String response = http.getString();
    StaticJsonDocument<1024> doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
      Serial.print("deserializeJson() gagal: ");
      Serial.println(error.c_str());
      return;
    }
    const char* message = doc["message"];
    tampilPesanScrolling(message, 300); 

  } else {
    String response = http.getString();
    StaticJsonDocument<1024> doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
      Serial.print("deserializeJson() gagal: ");
      Serial.println(error.c_str());
      return;
    }
    const char* message = doc["message"];
    tampilPesanScrolling(message, 300);
  }
  http.end();
}

void kirimData() {
  if (WiFi.status() != WL_CONNECTED) {
    tampilPesan("WiFi Error", "Cek Koneksi!", 2000);
    return;
  }
  if (nimInput.length() == 0) {
    tampilPesan("NIM Kosong", "Dibatalkan", 2000);
    return;
  }
  HTTPClient http;
  http.begin(serverName + "/kartu-rfid" + "?hanz-key=LRXxRGHjnt8rxxLuLfiGkMRuxtH1HbUQu4YkJtFVA5FcMVFHFJxS");
  http.addHeader("Content-Type", "application/json");

  String jsonPayload = "{\"id\":\"" + uidKartu + "\",\"nim\":\"" + nimInput + "\"}";
  int httpResponseCode = http.POST(jsonPayload);
  
  if (httpResponseCode == 201) {
    String response = http.getString();
    // Tampilkan respons dari server di LCD
    tampilPesanScrolling("Silahkan cek email student anda untuk verifikasi", 200); 
  } else {
    String response = http.getString();
    StaticJsonDocument<1024> doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
      Serial.print("deserializeJson() gagal: ");
      Serial.println(error.c_str());
      return;
    }
    const char* message = doc["message"];
    tampilPesanScrolling(message, 300);
  }
  http.end();
}

// Fungsi baru untuk menampilkan teks berjalan di baris pertama LCD
void tampilPesanScrolling(String longMessage, int scrollSpeed) {
  int messageLength = longMessage.length();
  // Pesan hanya akan di-scroll jika lebih panjang dari 16 karakter
  if (messageLength <= 16) {
    tampilPesan(longMessage);
    return;
  }
  
  // Looping untuk efek scroll
  for (int i = 0; i <= messageLength - 16; i++) {
    // Ambil 16 karakter dari pesan untuk ditampilkan
    String subMessage = longMessage.substring(i, i + 16);
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(subMessage);
    delay(scrollSpeed); // Atur kecepatan scroll
  }
}

