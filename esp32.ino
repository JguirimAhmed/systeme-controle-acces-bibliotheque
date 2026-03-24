#include <Keypad.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <ESP32Servo.h>

// === LCD I2C ===
LiquidCrystal_I2C lcd(0x27, 16, 4); // 16x4 display

// === Keypad ===
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {13, 14, 15, 16}; 
byte colPins[COLS] = {17, 18, 19, 23};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// === Password ===
String correctPassword = "123456";
String enteredPassword = "";
const int maxLength = 6;

// === Nombre de places ===
const int Nombre_de_place_maximal = 4; // Maximum number of places
int Nombre_de_place = Nombre_de_place_maximal; // Current number of places

// === Servo + Bouton ===
const int servoPin = 32;
const int buttonPin = 33; // Bouton d'ouverture manuelle
bool doorOpen = false;

// === LEDs pour état visuel (optionnel) ===
const int led1Pin = 26; // LED verte (porte ouverte)
const int led2Pin = 27; // LED rouge (porte fermée)

Servo doorServo;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("🚀 ESP32 Password + Button + Serial Door Control Ready");

  // LCD
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.print("Enter Password:");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal); // Display initial places

  // Servo
  doorServo.setPeriodHertz(50);
  doorServo.attach(servoPin, 500, 2400);
  doorServo.write(0); // porte fermée

  // Bouton
  pinMode(buttonPin, INPUT_PULLUP); // bouton entre GND et GPIO33

  // LEDs
  pinMode(led1Pin, OUTPUT);
  pinMode(led2Pin, OUTPUT);
  digitalWrite(led1Pin, LOW);
  digitalWrite(led2Pin, HIGH);
}

void loop() {
  // --- Partie Clavier ---
  char key = keypad.getKey();
  if (key) {
    Serial.print("Key pressed: ");
    Serial.println(key);

    if (key == '#') checkPassword();
    else if (key == '*') clearPassword();
    else if (enteredPassword.length() < maxLength) addToPassword(key);
  }

  // --- Partie Réception Série ---
  /*
  if (Serial.available()) {
    String message = Serial.readStringUntil('\n');
    message.trim();
    int number = message.toInt();
    Serial.println("Message reçu : " + message);

    if (number == 1) {
      if (Nombre_de_place > 0) {
        Nombre_de_place--; // Decrease place count
        openDoor("Serial");
        updatePlaceDisplay(); // Update LCD with new place count
      } else {
        lcd.clear();
        lcd.print("No Places Left!");
        lcd.setCursor(0, 2); // Third line
        lcd.print("Places: ");
        lcd.print(Nombre_de_place);
        lcd.print("/");
        lcd.print(Nombre_de_place_maximal);
        Serial.println("❌ No places available");
        delay(2000);
        clearPassword();
      }
    }
    else if (number == 0) closeDoor("Serial");
  }*/
  // --- Partie Réception Série ---
if (Serial.available()) {
  String message = Serial.readStringUntil('\n');
  message.trim();
  
  // ✅ Vérification EXCLUSIVE de "0" et "1"
  if (message == "1") {
    Serial.println("✅ Ouverture via Serial");
    if (Nombre_de_place > 0) {
      Nombre_de_place--;
      openDoor("Serial");
      updatePlaceDisplay();
    } else {
      lcd.clear();
      lcd.print("No Places Left!");
      lcd.setCursor(0, 2);
      lcd.print("Places: ");
      lcd.print(Nombre_de_place);
      lcd.print("/");
      lcd.print(Nombre_de_place_maximal);
      Serial.println("❌ No places available");
      delay(2000);
      clearPassword();
    }
  } 
  else if (message == "0") {
    Serial.println("✅ Fermeture via Serial");
    closeDoor("Serial");
  }
  // ❌ Tous les autres messages sont complètement ignorés (pas de else)
}

  // --- Bouton manuel ---
  if (digitalRead(buttonPin) == LOW) {
    delay(100); // anti-rebond
    if (digitalRead(buttonPin) == LOW) {
      Serial.println("🟢 Bouton pressé - ouverture manuelle");
      if (Nombre_de_place < Nombre_de_place_maximal) {
        Nombre_de_place++; // Increase place count if below max
      }
      openDoor("Button");
      updatePlaceDisplay(); // Update LCD with new place count
    }
    while (digitalRead(buttonPin) == LOW); // attendre relâchement
  }
}

// ====== Fonctions mot de passe ======

void addToPassword(char key) {
  enteredPassword += key;
  lcd.setCursor(enteredPassword.length() - 1, 1);
  lcd.print("*");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal); // Update place count
}

void clearPassword() {
  enteredPassword = "";
  lcd.clear();
  lcd.print("Enter Password:");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal); // Show place count after clearing
}

void checkPassword() {
  lcd.clear();

  if (enteredPassword == correctPassword) {
    if (Nombre_de_place > 0) {
      Serial.println("✅ Mot de passe correct - Ouverture...");
      lcd.print("Access Granted!");
      lcd.setCursor(0, 2); // Third line
      lcd.print("Places: ");
      lcd.print(Nombre_de_place);
      lcd.print("/");
      lcd.print(Nombre_de_place_maximal);
      // Removed Nombre_de_place--; to not decrease place count for password entry
      doorOpen = true;
      openDoor("Password");
      updatePlaceDisplay(); // Update LCD with new place count
    } else {
      lcd.print("No Places Left!");
      lcd.setCursor(0, 2); // Third line
      lcd.print("Places: ");
      lcd.print(Nombre_de_place);
      lcd.print("/");
      lcd.print(Nombre_de_place_maximal);
      Serial.println("❌ No places available");
      delay(2000);
      clearPassword();
    }
  } else {
    Serial.println("❌ Mot de passe incorrect");
    lcd.print("Wrong Password!");
    lcd.setCursor(0, 2); // Third line
    lcd.print("Places: ");
    lcd.print(Nombre_de_place);
    lcd.print("/");
    lcd.print(Nombre_de_place_maximal);
    delay(2000);
    clearPassword();
  }
}

// ====== Fonctions porte ======

void openDoor(String source) {
  Serial.println("🔓 " + source + ": Door Opening");
  lcd.clear();
  lcd.print(source + ": Open"); 
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal);
  doorServo.attach(servoPin, 500, 2400);
  doorServo.write(90);
  
  doorOpen = true;
  digitalWrite(led1Pin, HIGH);
  digitalWrite(led2Pin, LOW);

  // Porte reste ouverte 10 secondes
  delay(1500);
  disableServo();
  lcd.clear();
  lcd.print("Door Opened");
  lcd.setCursor(0, 1);
  lcd.print("Auto close 10s");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal);
  delay(10000);

  // Fermeture automatique
  closeDoor("Auto");
}

void closeDoor(String source) {
  Serial.println("🔒 " + source + ": Door Closing");
  lcd.clear();
  lcd.print(source + ": Closing");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal);
  doorServo.attach(servoPin, 500, 2400);
  doorServo.write(0);
  doorOpen = false;
  digitalWrite(led1Pin, LOW);
  digitalWrite(led2Pin, HIGH);
  delay(2000);
  disableServo();
  lcd.clear();
  lcd.print("Door Closed");
  lcd.setCursor(0, 1);
  lcd.print("Locked");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal);
  delay(2000);
  clearPassword();
}

void disableServo() {
  doorServo.detach();
  Serial.println("⚙️ Servo désactivé");
}

// ====== Nouvelle fonction pour mettre à jour l'affichage ======
void updatePlaceDisplay() {
  lcd.clear();
  lcd.print("Action Done");
  lcd.setCursor(0, 2); // Third line
  lcd.print("Places: ");
  lcd.print(Nombre_de_place);
  lcd.print("/");
  lcd.print(Nombre_de_place_maximal);
  delay(2000);
  clearPassword();
}