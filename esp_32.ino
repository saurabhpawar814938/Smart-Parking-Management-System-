// =============================================
// Phase 2: ESP32 + 4 IR Sensors + Firebase
// Smart Parking Management System
// =============================================

//#include <WiFi.h>
//#include <FirebaseESP32.h>

// ===== WIFI SETTINGS =====
//#define WIFI_SSID "CMF by Nothing Phone 1"
//#define WIFI_PASSWORD "Vamshi@#123"

// ===== FIREBASE SETTINGS =====
//#define FIREBASE_HOST "smart-parking-system-4ca7c-default-rtdb.firebaseio.com"
//#define FIREBASE_AUTH "OnS2juY0Z8dNgzDfvWxZ1Yj8whqA0r7WvLyovp3A"

#include <WiFi.h>
#include <Firebase_ESP_Client.h>
// =============================================
// ENTRY / EXIT + SERVO ADDITION
// =============================================
#include <ESP32Servo.h>

// ===== WIFI =====
#define WIFI_SSID "ESP_TEST1"
#define WIFI_PASSWORD "0123456789"

// =============================================
// LCD + NTP ADDITION - Add to existing code
// =============================================

#include <LiquidCrystal_I2C.h>
#include <time.h>

// ===== LCD SETTINGS =====
// SDA = GPIO 21, SCL = GPIO 22 (ESP32 default I2C pins)
#define LCD_ADDRESS 0x27        // Change to 0x3F if display doesn't work
#define LCD_COLUMNS 16
#define LCD_ROWS    2

// ===== NTP SETTINGS =====
#define NTP_SERVER   "pool.ntp.org"
#define GMT_OFFSET   19800      // IST = UTC+5:30 = 19800 seconds
#define DAYLIGHT_OFFSET 0

// ===== LCD OBJECT =====
LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLUMNS, LCD_ROWS);

// ===== LCD TIMING =====
unsigned long lcdTimer       = 0;
int           lcdScreen      = 0;   // 0=Title, 1=Time, 2=Slots
#define LCD_INTERVAL 3000           // 3 seconds per screen

// ===== FIREBASE =====
#define API_KEY "OnS2juY0Z8dNgzDfvWxZ1Yj8whqA0r7WvLyovp3A"
#define DATABASE_URL "https://smart-parking-system-4ca7c-default-rtdb.firebaseio.com/"

// ===== PINS =====
int irPin1 = 15;
int irPin2 = 4;
int irPin3 = 5;
int irPin4 = 18;
int ledPin = 2;

// ===== BOOKING LED PINS =====
int bookingLed1 = 25;
int bookingLed2 = 26;
int bookingLed3 = 27;
int bookingLed4 = 14;

// ===== LCD PRIORITY MESSAGE =====
bool lcdPriorityActive = false;
unsigned long lcdPriorityUntil = 0;

// ===== ENTRY / EXIT PINS =====
#define ENTRY_IR_PIN 32   // Outside parking
#define EXIT_IR_PIN  33   // Inside parking

// ===== SERVO =====
#define SERVO_PIN    19   // Servo control pin
Servo gateServo;

// ===== SERVO POSITIONS =====
#define SERVO_CLOSED 55
#define SERVO_OPEN   120

// ===== IR SENSOR ACTIVE STATE =====
// Most IR sensors give LOW when object detected.
// If your IR sensor gives HIGH on detection, change LOW to HIGH.
#define IR_ACTIVE LOW

// ===== GATE DIRECTION STATE =====
enum GateDirection {
    GATE_IDLE,
    VEHICLE_ENTERING,
    VEHICLE_EXITING
};

GateDirection gateDirection = GATE_IDLE;

// ===== GATE STATE =====
bool gateOpen = false;

// ===== ENTRY/EXIT DETECTION STATE (simple debounce) =====
bool entryLastState = HIGH;
bool exitLastState  = HIGH;
unsigned long lastEntryChange = 0;
unsigned long lastExitChange  = 0;
#define IR_DEBOUNCE_MS 80



// ===== BOOKING FETCH TIMER =====
unsigned long bookingTimer = 0;
#define BOOKING_CHECK_INTERVAL 5000   // Check every 5 seconds

// ===== SLOT STATUS FROM FIREBASE =====
// These store status of each slot fetched from Firebase
String slot1Status = "vacant";
String slot2Status = "vacant";
String slot3Status = "vacant";
String slot4Status = "vacant";  

// ===== FIREBASE OBJECTS =====
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ===== PREVIOUS VALUES =====
int prev1 = -1, prev2 = -1, prev3 = -1, prev4 = -1;

// ===== SETUP =====
void setup() {
Serial.begin(115200);

pinMode(irPin1, INPUT);
pinMode(irPin2, INPUT);
pinMode(irPin3, INPUT);
pinMode(irPin4, INPUT);
pinMode(ledPin, OUTPUT);

    // ===== BOOKING LED SETUP =====
    pinMode(bookingLed1, OUTPUT);
    pinMode(bookingLed2, OUTPUT);
    pinMode(bookingLed3, OUTPUT);
    pinMode(bookingLed4, OUTPUT);

    digitalWrite(bookingLed1, LOW);
    digitalWrite(bookingLed2, LOW);
    digitalWrite(bookingLed3, LOW);
    digitalWrite(bookingLed4, LOW);

    // Init booking timer
    bookingTimer = millis();

    // ===== ENTRY / EXIT + SERVO INIT =====
    pinMode(ENTRY_IR_PIN, INPUT);
    pinMode(EXIT_IR_PIN,  INPUT);

    // Read initial states
    entryLastState = digitalRead(ENTRY_IR_PIN);
    exitLastState  = digitalRead(EXIT_IR_PIN);
    lastEntryChange = millis();
    lastExitChange  = millis();

    // Attach servo (ESP32 PWM timers)
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
    ESP32PWM::allocateTimer(2);
    ESP32PWM::allocateTimer(3);
    gateServo.setPeriodHertz(50); // 50 Hz
    gateServo.attach(SERVO_PIN, 500, 2400);

    // Start closed
    gateServo.write(SERVO_CLOSED);
    gateOpen = false;
    Serial.println("Gate initialized: CLOSED (55°)");


// WiFi
WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
Serial.print("Connecting");

    // ===== LCD INIT - ADD AFTER WiFi connected =====
    lcd.init();
    lcd.backlight();
    lcd.clear();

    // ===== NTP INIT - ADD AFTER WiFi connected =====
    configTime(GMT_OFFSET, DAYLIGHT_OFFSET, NTP_SERVER);
    Serial.println("NTP Time Syncing...");
    delay(2000);  // Wait for NTP sync

    // Show startup message
    lcd.setCursor(0, 0);
    lcd.print("IoT Smart ");
    lcd.setCursor(0, 1);
    lcd.print("Parking System");
    delay(3000);

    // Initialize LCD timer
    lcdTimer = millis();
    lcdScreen = 0;
    Serial.println("LCD Ready!");

while (WiFi.status() != WL_CONNECTED) {
delay(500);
Serial.print(".");
}

Serial.println("\nWiFi Connected");

// Firebase config
config.api_key = API_KEY;
config.database_url = DATABASE_URL;

config.signer.tokens.legacy_token = "OnS2juY0Z8dNgzDfvWxZ1Yj8whqA0r7WvLyovp3A";

Firebase.begin(&config, &auth);
Firebase.reconnectWiFi(true);
Firebase.ready();
}

// =============================================
// GET FORMATTED TIME STRING FROM NTP
// =============================================
// =============================================
// GET FORMATTED TIME STRING FROM NTP (WITH AM/PM)
// =============================================
String getNTPTime() {
    struct tm timeinfo;

    if (!getLocalTime(&timeinfo)) {
        return "Time Sync...";
    }

    char timeStr[17];
    // Format: HH:MM:SS AM/PM
    strftime(timeStr, sizeof(timeStr), "%I:%M:%S %p", &timeinfo);
    // Output example: "02:35:22 PM     "
    return String(timeStr);
}

// =============================================
// GET FORMATTED DATE STRING FROM NTP
// =============================================
String getNTPDate() {
    struct tm timeinfo;

    if (!getLocalTime(&timeinfo)) {
        return "Syncing NTP...";
    }

    char dateStr[17];
    // Format: Day DD Mon YYYY
    strftime(dateStr, sizeof(dateStr), "%a %d %b %Y", &timeinfo);
    return String(dateStr);
}

// =============================================
// COUNT SLOT STATUS FROM PREVIOUS VALUES
// =============================================
// =============================================
// COUNT SLOT STATUS FROM FIREBASE DATA
// =============================================
void getSlotCounts(int &occupied, int &vacant, int &booked) {
    occupied = 0;
    vacant   = 0;
    booked   = 0;

    // Check slot1
    if      (slot1Status == "occupied") occupied++;
    else if (slot1Status == "vacant")   vacant++;
    else if (slot1Status == "booked")   booked++;

    // Check slot2
    if      (slot2Status == "occupied") occupied++;
    else if (slot2Status == "vacant")   vacant++;
    else if (slot2Status == "booked")   booked++;

    // Check slot3
    if      (slot3Status == "occupied") occupied++;
    else if (slot3Status == "vacant")   vacant++;
    else if (slot3Status == "booked")   booked++;

    // Check slot4
    if      (slot4Status == "occupied") occupied++;
    else if (slot4Status == "vacant")   vacant++;
    else if (slot4Status == "booked")   booked++;
}

// =============================================
// SHOW TITLE SCREEN ON LCD
// =============================================
void showTitleScreen() {
    lcd.clear();

    // Row 0: IoT Smart Parking  (16 chars exactly)
    lcd.setCursor(0, 0);
    lcd.print("IoT Smart ");  // Will auto truncate at 16

    // Row 1: centered "System"
    lcd.setCursor(0, 1);
    lcd.print("Parking System");
}


// =============================================
// FETCH ALL SLOT STATUS FROM FIREBASE
// =============================================
void fetchSlotStatusFromFirebase() {
    String status = "";

    // Fetch Slot 1
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot1/status")) {
        slot1Status = fbdo.stringData();
    }

    // Fetch Slot 2
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot2/status")) {
        slot2Status = fbdo.stringData();
    }

    // Fetch Slot 3
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot3/status")) {
        slot3Status = fbdo.stringData();
    }

    // Fetch Slot 4
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot4/status")) {
        slot4Status = fbdo.stringData();
    }

    Serial.println("Firebase Slots Fetched:");
    Serial.println("S1:" + slot1Status + " S2:" + slot2Status +
                   " S3:" + slot3Status + " S4:" + slot4Status);
}


// =============================================
// SHOW REAL TIME SCREEN ON LCD
// =============================================
void showTimeScreen() {
    lcd.clear();

    // Row 0: Time
    lcd.setCursor(0, 0);
    String t = getNTPTime();
    // Pad or truncate to 16 chars
    while (t.length() < 16) t += " ";
    lcd.print(t.substring(0, 16));

    // Row 1: Date
    lcd.setCursor(0, 1);
    String d = getNTPDate();
    while (d.length() < 16) d += " ";
    lcd.print(d.substring(0, 16));
}

// =============================================
// SHOW SLOT STATUS SCREEN ON LCD
// =============================================
// =============================================
// SHOW SLOT STATUS COUNT SCREEN ON LCD
// =============================================
void showSlotScreen() {
    lcd.clear();

    int occupied = 0, vacant = 0, booked = 0;
    getSlotCounts(occupied, vacant, booked);

    // Row 0: "Occ:X  Vac:X    "
    lcd.setCursor(0, 0);
    String row0 = "Occ:" + String(occupied) + "  Vac:" + String(vacant);
    while (row0.length() < 16) row0 += " ";
    lcd.print(row0.substring(0, 16));

    // Row 1: "Booked:X        "
    lcd.setCursor(0, 1);
    String row1 = "Booked:" + String(booked) + "  Tot:4";
    while (row1.length() < 16) row1 += " ";
    lcd.print(row1.substring(0, 16));
}

// =============================================
// SHOW INDIVIDUAL SLOT STATUS SCREEN
// =============================================
// =============================================
// SHORT STATUS LABEL HELPER FUNCTION
// =============================================
String getShortStatus(String status) {
    if (status == "occupied") return "OCC";
    else if (status == "booked")   return "BKD";
    else                           return "VAC";
}

// =============================================
// SHOW INDIVIDUAL SLOT STATUS SCREEN ON LCD
// =============================================
void showIndividualSlots() {
    lcd.clear();

    // Row 0: S1 and S2 status
    lcd.setCursor(0, 0);
    String row0 = "S1:" + getShortStatus(slot1Status) +
                  "  S2:" + getShortStatus(slot2Status);
    while (row0.length() < 16) row0 += " ";
    lcd.print(row0.substring(0, 16));

    // Row 1: S3 and S4 status
    lcd.setCursor(0, 1);
    String row1 = "S3:" + getShortStatus(slot3Status) +
                  "  S4:" + getShortStatus(slot4Status);
    while (row1.length() < 16) row1 += " ";
    lcd.print(row1.substring(0, 16));
}

// =============================================
// CHECK IF NO VACANT SLOT IS AVAILABLE
// =============================================
bool noVacantSlotsAvailable() {
    int occupied = 0;
    int vacant = 0;
    int booked = 0;

    getSlotCounts(occupied, vacant, booked);

    if (vacant == 0) {
        return true;
    } else {
        return false;
    }
}

// =============================================
// SHOW NO VACANT SLOT MESSAGE
// =============================================
void showNoVacantScreen() {
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print("No vacant slots");

    lcd.setCursor(0, 1);
    lcd.print("available");
}

// =============================================
// MAIN LCD UPDATE FUNCTION - CALL FROM LOOP
// =============================================
// =============================================
// MAIN LCD UPDATE FUNCTION - CALL FROM LOOP
// =============================================
// =============================================
// MAIN LCD UPDATE FUNCTION - CALL FROM LOOP
// =============================================
void updateLCD() {
    // ===== PRIORITY LCD MESSAGE =====
    // If outside IR shows "No vacant slots" or "Vacant Slots:X",
    // normal LCD rotation will pause for few seconds.
    if (lcdPriorityActive) {
        if ((long)(millis() - lcdPriorityUntil) < 0) {
            return;
        } else {
            lcdPriorityActive = false;
            lcdTimer = 0;
        }
    }
    unsigned long currentMillis = millis();

    if (currentMillis - lcdTimer >= LCD_INTERVAL) {
        lcdTimer = currentMillis;

        // Fetch latest Firebase slot status before LCD update
        if (Firebase.ready()) {
            fetchSlotStatusFromFirebase();
        }

        bool noVacant = noVacantSlotsAvailable();

        // If no vacant slot, show extra warning screen
        if (noVacant) {

            // Total 5 screens:
            // 0 = Title
            // 1 = No vacant message
            // 2 = Time
            // 3 = Slot count
            // 4 = Individual slot status

            if (lcdScreen > 4) {
                lcdScreen = 0;
            }

            switch (lcdScreen) {
                case 0:
                    showTitleScreen();
                    break;

                case 1:
                    showNoVacantScreen();
                    break;

                case 2:
                    showTimeScreen();
                    break;

                case 3:
                    showSlotScreen();
                    break;

                case 4:
                    showIndividualSlots();
                    break;
            }

            lcdScreen = (lcdScreen + 1) % 5;
        }

        // Normal condition: vacant slots available
        else {

            // Total 4 screens:
            // 0 = Title
            // 1 = Time
            // 2 = Slot count
            // 3 = Individual slot status

            if (lcdScreen > 3) {
                lcdScreen = 0;
            }

            switch (lcdScreen) {
                case 0:
                    showTitleScreen();
                    break;

                case 1:
                    showTimeScreen();
                    break;

                case 2:
                    showSlotScreen();
                    break;

                case 3:
                    showIndividualSlots();
                    break;
            }

            lcdScreen = (lcdScreen + 1) % 4;
        }
    }
}

// =============================================
// FETCH SLOT STATUS AND UPDATE LEDS
// Checks "status" field in Firebase
// Glows RED LED if status = "booked" or "occupied"
// =============================================
void fetchAndUpdateBookingLEDs() {

    Serial.println("=============================");
    Serial.println("Fetching Slot Status...");

    // ===== FETCH SLOT 1 =====
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot1/status")) {
        slot1Status = fbdo.stringData();
        Serial.println("Slot1: " + slot1Status);
    } else {
        Serial.println("Slot1 Fetch Failed: " + fbdo.errorReason());
    }

    // ===== FETCH SLOT 2 =====
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot2/status")) {
        slot2Status = fbdo.stringData();
        Serial.println("Slot2: " + slot2Status);
    } else {
        Serial.println("Slot2 Fetch Failed: " + fbdo.errorReason());
    }

    // ===== FETCH SLOT 3 =====
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot3/status")) {
        slot3Status = fbdo.stringData();
        Serial.println("Slot3: " + slot3Status);
    } else {
        Serial.println("Slot3 Fetch Failed: " + fbdo.errorReason());
    }

    // ===== FETCH SLOT 4 =====
    if (Firebase.RTDB.getString(&fbdo, "/slots/slot4/status")) {
        slot4Status = fbdo.stringData();
        Serial.println("Slot4: " + slot4Status);
    } else {
        Serial.println("Slot4 Fetch Failed: " + fbdo.errorReason());
    }

    Serial.println("Updating LEDs...");

    // ===== UPDATE LED SLOT 1 =====
    // LED ON if booked or occupied
    if (slot1Status == "booked" || slot1Status == "occupied") {
        digitalWrite(bookingLed1, HIGH);
        Serial.println("Slot1 LED → ON (" + slot1Status + ")");
    } else {
        digitalWrite(bookingLed1, LOW);
        Serial.println("Slot1 LED → OFF (vacant)");
    }

    // ===== UPDATE LED SLOT 2 =====
    if (slot2Status == "booked" || slot2Status == "occupied") {
        digitalWrite(bookingLed2, HIGH);
        Serial.println("Slot2 LED → ON (" + slot2Status + ")");
    } else {
        digitalWrite(bookingLed2, LOW);
        Serial.println("Slot2 LED → OFF (vacant)");
    }

    // ===== UPDATE LED SLOT 3 =====
    if (slot3Status == "booked" || slot3Status == "occupied") {
        digitalWrite(bookingLed3, HIGH);
        Serial.println("Slot3 LED → ON (" + slot3Status + ")");
    } else {
        digitalWrite(bookingLed3, LOW);
        Serial.println("Slot3 LED → OFF (vacant)");
    }

    // ===== UPDATE LED SLOT 4 =====
    if (slot4Status == "booked" || slot4Status == "occupied") {
        digitalWrite(bookingLed4, HIGH);
        Serial.println("Slot4 LED → ON (" + slot4Status + ")");
    } else {
        digitalWrite(bookingLed4, LOW);
        Serial.println("Slot4 LED → OFF (vacant)");
    }

    Serial.println("=============================");
}


// =============================================
// GATE CONTROL FUNCTIONS
// =============================================
// =============================================
// OPEN GATE
// =============================================
void openGate() {
    if (!gateOpen) {
        gateServo.write(SERVO_OPEN);
        gateOpen = true;
        Serial.println("Gate OPENED at 120 degree");
    }
}

// =============================================
// CLOSE GATE
// =============================================
void closeGate() {
    if (gateOpen) {
        gateServo.write(SERVO_CLOSED);
        gateOpen = false;
        Serial.println("Gate CLOSED at 55 degree");
    }
}

// =============================================
// IR EDGE DETECTION FUNCTION
// =============================================
bool detectEdge(int pin, bool &lastState, unsigned long &lastChange, unsigned long debounceMs) {
    bool currentState = digitalRead(pin);
    unsigned long now = millis();

    if (currentState != lastState && (now - lastChange > debounceMs)) {
        lastState = currentState;
        lastChange = now;
        return true;
    }

    return false;
}


// =============================================
// LCD TEXT FITTER - 16 CHARACTERS
// =============================================
String fitLCD16(String text) {
    while (text.length() < 16) text += " ";
    return text.substring(0, 16);
}

// =============================================
// SHOW TEMPORARY LCD MESSAGE
// This stops normal LCD rotation for few seconds
// =============================================
void showPriorityLCD(String line1, String line2, unsigned long durationMs) {
    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print(fitLCD16(line1));

    lcd.setCursor(0, 1);
    lcd.print(fitLCD16(line2));

    lcdPriorityActive = true;
    lcdPriorityUntil = millis() + durationMs;
}

// =============================================
// GET VACANT SLOT COUNT AT GATE
// This fetches latest Firebase data
// =============================================
int getVacantSlotsAtGate() {

    if (WiFi.status() == WL_CONNECTED && Firebase.ready()) {
        fetchSlotStatusFromFirebase();
    }

    int occupied = 0;
    int vacant = 0;
    int booked = 0;

    getSlotCounts(occupied, vacant, booked);

    Serial.println("===== GATE SLOT CHECK =====");
    Serial.println("Occupied: " + String(occupied));
    Serial.println("Vacant  : " + String(vacant));
    Serial.println("Booked  : " + String(booked));
    Serial.println("===========================");

    return vacant;
}


// =============================================
// HANDLE ENTRY / EXIT GATE LOGIC
// With vacant slot check when outside IR detects vehicle
// =============================================
void handleGateIR() {

    // ==================================================
    // OUTSIDE IR SENSOR DETECTED
    // ==================================================
    if (detectEdge(ENTRY_IR_PIN, entryLastState, lastEntryChange, IR_DEBOUNCE_MS)) {

        if (entryLastState == IR_ACTIVE) {

            // ==================================================
            // CASE 1: Vehicle wants to ENTER from outside
            // Check vacant slots first
            // ==================================================
            if (gateDirection == GATE_IDLE) {

                Serial.println("Outside IR detected: Vehicle wants to ENTER");

                int vacantSlots = getVacantSlotsAtGate();

                // ==============================================
                // NO VACANT SLOT AVAILABLE
                // Do not open servo
                // ==============================================
                if (vacantSlots <= 0) {

                    Serial.println("No vacant slots available. Gate will NOT open.");

                    closeGate();                 // keep gate closed
                    gateDirection = GATE_IDLE;   // stay idle

                    showPriorityLCD("No vacant slots", "available", 4000);

                    return;
                }

                // ==============================================
                // VACANT SLOT AVAILABLE
                // Open servo
                // ==============================================
                Serial.println("Vacant slots available: " + String(vacantSlots));
                Serial.println("Gate opening for entry.");

                showPriorityLCD("Vacant Slots:" + String(vacantSlots), "Gate Opening", 3000);

                gateDirection = VEHICLE_ENTERING;
                openGate();
            }

            // ==================================================
            // CASE 2: Vehicle was EXITING and reached outside IR
            // Close gate
            // ==================================================
            else if (gateDirection == VEHICLE_EXITING) {

                Serial.println("Outside IR detected: Vehicle EXIT completed");

                closeGate();
                gateDirection = GATE_IDLE;

                showPriorityLCD("Exit Complete", "Gate Closed", 2000);
            }
        }
    }

    // ==================================================
    // INSIDE IR SENSOR DETECTED
    // ==================================================
    if (detectEdge(EXIT_IR_PIN, exitLastState, lastExitChange, IR_DEBOUNCE_MS)) {

        if (exitLastState == IR_ACTIVE) {

            // ==================================================
            // CASE 1: Vehicle wants to EXIT from inside
            // Always allow exit, even if parking is full
            // ==================================================
            if (gateDirection == GATE_IDLE) {

                Serial.println("Inside IR detected: Vehicle wants to EXIT");

                gateDirection = VEHICLE_EXITING;
                openGate();

                showPriorityLCD("Vehicle Exiting", "Gate Opening", 3000);
            }

            // ==================================================
            // CASE 2: Vehicle was ENTERING and reached inside IR
            // Close gate
            // ==================================================
            else if (gateDirection == VEHICLE_ENTERING) {

                Serial.println("Inside IR detected: Vehicle ENTRY completed");

                closeGate();
                gateDirection = GATE_IDLE;

                showPriorityLCD("Entry Complete", "Gate Closed", 2000);
            }
        }
    }
}



// ===== UPDATE FUNCTION =====
// ===== UPDATE FUNCTION - BOOKING SAFE VERSION =====
void updateSlot(String slot, bool vacant) {
    String path = "/slots/" + slot + "/status";
    String newStatus = vacant ? "vacant" : "occupied";

    String currentStatus = "";

    // Read current Firebase status first
    if (Firebase.RTDB.getString(&fbdo, path)) {
        currentStatus = fbdo.stringData();
    }

    // If slot is booked and sensor says vacant, do not overwrite booking
    if (currentStatus == "booked" && vacant == true) {
        Serial.println(slot + " is BOOKED, not changing to vacant");
        return;
    }

    // If slot is booked and vehicle is detected, change to occupied
    if (currentStatus == "booked" && vacant == false) {
        newStatus = "occupied";
    }

    if (Firebase.RTDB.setString(&fbdo, path, newStatus)) {
        Serial.println(slot + " → " + newStatus);
    } else {
        Serial.println("Error: " + fbdo.errorReason());
    }
}


// ===== LOOP =====
void loop() {

    // ===== WIFI AUTO RECONNECT =====
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi Lost — Reconnecting...");
        WiFi.disconnect();
        delay(1000);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        int retry = 0;
        while (WiFi.status() != WL_CONNECTED && retry < 20) {
            delay(500);
            Serial.print(".");
            retry++;
        }
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("\nWiFi Reconnected!");
        } else {
            Serial.println("\nReconnect Failed — Restarting...");
            ESP.restart();
        }
    }

        // ===== ENTRY / EXIT GATE LOGIC =====
    // Entry IR (outside) -> OPEN gate at 120°
        // ===== ENTRY / EXIT GATE LOGIC =====
    handleGateIR();

    // ===== YOUR EXISTING IR SENSOR CODE =====
    int s1 = digitalRead(irPin1);
    int s2 = digitalRead(irPin2);
    int s3 = digitalRead(irPin3);
    int s4 = digitalRead(irPin4);

    if (s1 != prev1) { prev1 = s1; updateSlot("slot1", s1 != LOW); }
    if (s2 != prev2) { prev2 = s2; updateSlot("slot2", s2 != LOW); }
    if (s3 != prev3) { prev3 = s3; updateSlot("slot3", s3 != LOW); }
    if (s4 != prev4) { prev4 = s4; updateSlot("slot4", s4 != LOW); }

    digitalWrite(ledPin, (s1==LOW || s2==LOW || s3==LOW || s4==LOW));

    delay(500);

    // ===== LCD UPDATE =====
    updateLCD();

    // ===== BOOKING LED CHECK EVERY 5 SECONDS =====
    unsigned long currentMillis = millis();
    if (currentMillis - bookingTimer >= BOOKING_CHECK_INTERVAL) {
        bookingTimer = currentMillis;
        fetchAndUpdateBookingLEDs();   // Fetch Firebase + Update LEDs
    }
}