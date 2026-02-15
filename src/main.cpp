#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <DNSServer.h>
#include <Preferences.h>

// ================= Configuration =================
#define AP_SSID "ESP32-CONFIG"
#define AP_PASS "12345678"

// Default values
#define DEV_NAME "smart_dev"
#define DEV_ID "1101"
#define DEFAULT_VAR1 12
#define DEFAULT_VAR2 2.4
#define DEFAULT_VAR3 false

// Global variables
String deviceName;
String deviceId;        // Fixed - only shown, not editable
int i_value;
float d_value;
bool tf_val;

// ============ Global Objects ============
WebServer server(80);
DNSServer dnsServer;
Preferences preferences;
bool configMode = true;
SemaphoreHandle_t configMutex;

// ============ File System Functions ============
bool initFileSystem() {
    if (!LittleFS.begin(true)) {
        Serial.println("❌ LittleFS Mount Failed");
        return false;
    }
    Serial.println("✅ LittleFS mounted");
    return true;
}

// ============ Preferences (NVS) Functions ============


//  * Load values from Preferences (non-volatile storage)
//  * This runs at startup to get saved values




void loadFromPreferences() {
    // Open preferences in read-only mode
    preferences.begin("esp-config", false);  // false = read/write
    
    // Generate default device name from MAC address if not set
    String defaultName = "Device_" + String((uint32_t)ESP.getEfuseMac(), HEX);
    defaultName.toUpperCase();
    
    // Read values or use defaults if not exist
    deviceName = preferences.getString("dev_name", defaultName);
    deviceId = DEV_ID;  // Fixed - always from #define
    i_value = preferences.getInt("var1", DEFAULT_VAR1);
    d_value = preferences.getFloat("var2", DEFAULT_VAR2);
    tf_val = preferences.getBool("var3", DEFAULT_VAR3);
    
    // Print loaded values
    Serial.println("📋 Loaded from Preferences:");
    Serial.println("  Device Name: " + deviceName);
    Serial.println("  Device ID: " + deviceId);
    Serial.println("  var1: " + String(i_value));
    Serial.println("  var2: " + String(d_value));
    Serial.println("  var3: " + String(tf_val));
    
    preferences.end();
}


//  * Save values to Preferences
//  * This runs when user updates configuration

bool saveToPreferences(String newName, int newVar1, float newVar2, bool newVar3) {
    // Open preferences in write mode
    preferences.begin("esp-config", false);
    
    // Save values
    preferences.putString("dev_name", newName);
    preferences.putInt("var1", newVar1);
    preferences.putFloat("var2", newVar2);
    preferences.putBool("var3", newVar3);
    
    // Verify save was successful
    bool success = true;
    if (preferences.getString("dev_name", "") != newName) success = false;
    if (preferences.getInt("var1", 0) != newVar1) success = false;
    
    preferences.end();
    
    if (success) {
        Serial.println("✅ Saved to Preferences");
    } else {
        Serial.println("❌ Failed to save to Preferences");
    }
    
    return success;
}

// ============ API Handlers ============

/**
 * GET /api/config
 * Returns current configuration as JSON
 * Device ID is fixed and always included
 */
void handleGetConfig() {
    JsonDocument doc;
    
    xSemaphoreTake(configMutex, portMAX_DELAY);
    
    doc["deviceName"] = deviceName;
    doc["deviceId"] = deviceId;        // Fixed value - for display only
    doc["i_value"] = i_value;
    doc["d_value"] = d_value;
    doc["tf_val"] = tf_val;
    doc["uptime"] = millis() / 1000;
    doc["freeHeap"] = ESP.getFreeHeap();
    doc["resetReason"] = esp_reset_reason();  // Why device restarted
    
    xSemaphoreGive(configMutex);
    
    String response;
    serializeJson(doc, response);
    server.send(200, "application/json", response);
    
    Serial.println("📤 Sent config to client");
}

/**
 * POST /api/config
 * Updates configuration from JSON
 * Device ID is ignored if sent (it's fixed)
 */
void handleUpdateConfig() {
    if (!server.hasArg("plain")) {
        server.send(400, "text/plain", "Missing data");
        return;
    }
    
    String jsonData = server.arg("plain");
    Serial.println("📥 Received config: " + jsonData);
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, jsonData);
    
    if (error) {
        Serial.println("❌ JSON parse failed: " + String(error.c_str()));
        server.send(400, "text/plain", "Invalid JSON");
        return;
    }
    
    // Extract values from JSON
    String newName = doc["deviceName"] | deviceName;
    int newVar1 = doc["i_value"] | i_value;
    float newVar2 = doc["d_value"] | d_value;
    bool newVar3 = doc["tf_val"] | tf_val;
    
    // Device ID is fixed - ignore any sent value
    // String newId = doc["deviceId"] | deviceId;  // NOT USED
    
    // Save to Preferences first
    if (!saveToPreferences(newName, newVar1, newVar2, newVar3)) {
        server.send(500, "text/plain", "Failed to save to flash");
        return;
    }
    
    // Update in-memory variables
    xSemaphoreTake(configMutex, portMAX_DELAY);
    
    deviceName = newName;
    // deviceId remains unchanged (fixed)
    i_value = newVar1;
    d_value = newVar2;
    tf_val = newVar3;
    
    xSemaphoreGive(configMutex);
    
    // Success response
    server.send(200, "text/plain", "Configuration saved. Device will restart with new settings.");
    
    Serial.println("✅ Configuration updated in memory");
    Serial.println("  New Name: " + deviceName);
    Serial.println("  New var1: " + String(i_value));
    Serial.println("  New var2: " + String(d_value));
    Serial.println("  New var3: " + String(tf_val));
    
    // Delay then restart
    delay(1000);
    ESP.restart();
}

/**
 * POST /api/reset
 * Reset all configurable values to defaults
 * Device ID stays fixed
 */
void handleResetConfig() {
    xSemaphoreTake(configMutex, portMAX_DELAY);
    
    // Reset to defaults
    deviceName = "Device_" + String((uint32_t)ESP.getEfuseMac(), HEX);
    // deviceId unchanged
    i_value = DEFAULT_VAR1;
    d_value = DEFAULT_VAR2;
    tf_val = DEFAULT_VAR3;
    
    xSemaphoreGive(configMutex);
    
    // Save defaults to Preferences
    saveToPreferences(deviceName, i_value, d_value, tf_val);
    
    server.send(200, "text/plain", "Configuration reset to defaults. Restarting...");
    
    Serial.println("↺ Reset to defaults");
    delay(1000);
    ESP.restart();
}

/**
 * POST /api/restart
 * Restart the device
 */
void handleRestart() {
    server.send(200, "text/plain", "Restarting...");
    delay(100);
    ESP.restart();
}

/**
 * POST /api/exit
 * Exit configuration mode and continue to main app
 */
void handleExitConfig() {
    configMode = false;
    server.send(200, "text/plain", "Exiting configuration mode");
    Serial.println("🚪 Exiting config mode");
}

// ============ OTA Update Handlers ============

void handleOTAUpdate() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", (Update.hasError()) ? "Update Failed" : "Update Successful");
    delay(1000);
    ESP.restart();
}

void handleOTAUpload() {
    HTTPUpload& upload = server.upload();
    
    if (upload.status == UPLOAD_FILE_START) {
        Serial.printf("📦 Firmware update started: %s\n", upload.filename.c_str());
        Serial.printf("  Size: %u bytes\n", upload.totalSize);
        
        // Start update process
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            Update.printError(Serial);
        }
    } 
    else if (upload.status == UPLOAD_FILE_WRITE) {
        // Write chunk to flash
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.printError(Serial);
        }
    } 
    else if (upload.status == UPLOAD_FILE_END) {
        // Finish update
        if (Update.end(true)) {
            Serial.printf("✅ Update successful: %u bytes\n", upload.totalSize);
        } else {
            Update.printError(Serial);
        }
    }
}

// ============ Web Server Setup ============

void setupWebServer() {
    // Start DNS server for captive portal
    dnsServer.start(53, "*", WiFi.softAPIP());

    // Serve static files from LittleFS
    server.on("/", HTTP_GET, []() {
        File file = LittleFS.open("/index.html", "r");
        if (!file) {
            server.send(404, "text/plain", "index.html not found");
            return;
        }
        server.streamFile(file, "text/html");
        file.close();
    });
    
    server.on("/style.css", HTTP_GET, []() {
        File file = LittleFS.open("/style.css", "r");
        if (!file) {
            server.send(404, "text/plain", "style.css not found");
            return;
        }
        server.streamFile(file, "text/css");
        file.close();
    });
    
    server.on("/script.js", HTTP_GET, []() {
        File file = LittleFS.open("/script.js", "r");
        if (!file) {
            server.send(404, "text/plain", "script.js not found");
            return;
        }
        server.streamFile(file, "application/javascript");
        file.close();
    });
    
    server.on("/favicon.ico", HTTP_GET, []() {
        server.send(204);
    });
    
    // API endpoints
    server.on("/api/config", HTTP_GET, handleGetConfig);
    server.on("/api/config", HTTP_POST, handleUpdateConfig);
    server.on("/api/reset", HTTP_POST, handleResetConfig);
    server.on("/api/restart", HTTP_POST, handleRestart);
    server.on("/api/exit", HTTP_POST, handleExitConfig);
    
    // OTA Update
    server.on("/update", HTTP_POST, handleOTAUpdate, handleOTAUpload);
    
    server.begin();
    Serial.println("🌐 HTTP server started");
    Serial.println("  Endpoints:");
    Serial.println("  GET  /api/config  - Get config");
    Serial.println("  POST /api/config  - Update config");
    Serial.println("  POST /api/reset   - Reset to defaults");
    Serial.println("  POST /api/restart - Restart device");
    Serial.println("  POST /api/exit    - Exit config mode");
    Serial.println("  POST /update      - OTA firmware update");
}

// ============ Configuration Portal ============

void startConfigPortal() {
    Serial.println("\n🔧 Starting Configuration Portal");
    Serial.println("================================");
    
    // Initialize file system
    if (!initFileSystem()) {
        Serial.println("❌ Cannot continue without filesystem");
        return;
    }
    
    // Create mutex for thread safety
    configMutex = xSemaphoreCreateMutex();
    
    // Load configuration from Preferences
    loadFromPreferences();
    
    // Start WiFi Access Point
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
    
    if (!WiFi.softAP(AP_SSID, AP_PASS)) {
        Serial.println("❌ AP start failed!");
        LittleFS.end();
        return;
    }
    
    Serial.println("✅ Access Point started");
    Serial.print("📡 SSID: "); Serial.println(AP_SSID);
    Serial.print("🔑 Password: "); Serial.println(AP_PASS);
    Serial.print("🌐 IP Address: "); Serial.println(WiFi.softAPIP());
    
    // Setup web server
    setupWebServer();
    
    // Portal timeout (5 minutes)
    unsigned long portalStartTime = millis();
    unsigned long portalTimeout = 300000; // 5 minutes
    
    Serial.println("⏱️ Portal will auto-exit in 5 minutes");
    Serial.println("📱 Connect and navigate to http://192.168.4.1");
    Serial.println("================================");
    
    // Main portal loop
    while (configMode) {
        dnsServer.processNextRequest();
        server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(10));
        
        // Auto exit after timeout
        if (millis() - portalStartTime > portalTimeout) {
            Serial.println("⏰ Configuration portal timeout");
            configMode = false;
        }
    }
    
    // Cleanup
    dnsServer.stop();
    server.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    LittleFS.end();
    
    Serial.println("✅ Configuration portal ended");
    Serial.println("================================");
}

// ============ Main Arduino/Esp Functions ============

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n\n🚀 ESP32 Universal Config Portal");
    Serial.println("==================================");
    
    // Run configuration portal
    startConfigPortal();
    
    // Display final configuration before starting main app
    Serial.println("\n📋 Final Configuration for Main App:");
    Serial.println("==================================");
    xSemaphoreTake(configMutex, portMAX_DELAY);
    Serial.println("  Device Name: " + deviceName);
    Serial.println("  Device ID: " + deviceId);
    Serial.println("  Variable 1 (int): " + String(i_value));
    Serial.print("  Variable 2 (float): "); Serial.println(d_value);
    Serial.println("  Variable 3 (bool): " + String(tf_val ? "true" : "false"));
    xSemaphoreGive(configMutex);
    
    Serial.println("\n💡 Starting main application...");
    Serial.println("==================================\n");
}

void loop() {
    // YOUR APPLICATION CODE GOES HERE
    // Use the configured variables: deviceName, deviceId, i_value, d_value, tf_val
    
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint > 10000) {  // Print every 10 seconds
        lastPrint = millis();
        Serial.println("📊 App running with config:");
        Serial.println("  Device: " + deviceName + " (ID: " + deviceId + ")");
        Serial.println("  Settings: var1=" + String(i_value) + 
                      ", var2=" + String(d_value) + 
                      ", var3=" + String(tf_val ? "true" : "false"));
    }
    
    vTaskDelay(pdMS_TO_TICKS(1000));
}