#include "esp_camera.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "quirc.h"
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <addons/TokenHelper.h>

/* ======== Configuration Wi-Fi ======== */
#define WIFI_SSID "OPPO Reno11 F 5G"
#define WIFI_PASSWORD "k2cha8x2"

/* ======== Configuration Firebase ======== */
#define API_KEY "AIzaSyClFty38Qh0fFQ_8Ex4W8xLeFUSgYTG42g"
#define DATABASE_URL "https://qr-code-information-84376-default-rtdb.firebaseio.com/utilisateurs"
#define USER_EMAIL "QR_code_project@gmail.com"
#define USER_PASSWORD "QR_CODE"

FirebaseData fbdo;
FirebaseConfig config;
FirebaseAuth auth;

/* ======================================== Task handle */
TaskHandle_t QRCodeReader_Task;

/* ======================================== Select camera model */
#define CAMERA_MODEL_AI_THINKER

#if defined(CAMERA_MODEL_AI_THINKER)
  #define PWDN_GPIO_NUM     32
  #define RESET_GPIO_NUM    -1
  #define XCLK_GPIO_NUM      0
  #define SIOD_GPIO_NUM     26
  #define SIOC_GPIO_NUM     27
  #define Y9_GPIO_NUM       35
  #define Y8_GPIO_NUM       34
  #define Y7_GPIO_NUM       39
  #define Y6_GPIO_NUM       36
  #define Y5_GPIO_NUM       21
  #define Y4_GPIO_NUM       19
  #define Y3_GPIO_NUM       18
  #define Y2_GPIO_NUM        5
  #define VSYNC_GPIO_NUM    25
  #define HREF_GPIO_NUM     23
  #define PCLK_GPIO_NUM     22
#else
  #error "Camera model not selected"
#endif

/* ======================================== Variables */
struct quirc *q = NULL;
uint8_t *image = NULL;
camera_fb_t *fb = NULL;
struct quirc_code code;
struct quirc_data data;
quirc_decode_error_t err;
String QRCodeResult = "";
bool firebaseReady = false;

/* ________________________________________________________________________________ SETUP */
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
  
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW);

  Serial.begin(115200);

  /* ---------------------------------------- Wi-Fi connection */
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(500);

  /* ---------------------------------------- Firebase config */
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  unsigned long startTime = millis();
  while (!Firebase.ready() && (millis() - startTime < 10000)) delay(100);
  firebaseReady = Firebase.ready();

  if (firebaseReady) testFirebaseConnection();

  /* ---------------------------------------- Camera config */
  camera_config_t camConfig;
  camConfig.ledc_channel = LEDC_CHANNEL_0;
  camConfig.ledc_timer = LEDC_TIMER_0;
  camConfig.pin_d0 = Y2_GPIO_NUM;
  camConfig.pin_d1 = Y3_GPIO_NUM;
  camConfig.pin_d2 = Y4_GPIO_NUM;
  camConfig.pin_d3 = Y5_GPIO_NUM;
  camConfig.pin_d4 = Y6_GPIO_NUM;
  camConfig.pin_d5 = Y7_GPIO_NUM;
  camConfig.pin_d6 = Y8_GPIO_NUM;
  camConfig.pin_d7 = Y9_GPIO_NUM;
  camConfig.pin_xclk = XCLK_GPIO_NUM;
  camConfig.pin_pclk = PCLK_GPIO_NUM;
  camConfig.pin_vsync = VSYNC_GPIO_NUM;
  camConfig.pin_href = HREF_GPIO_NUM;
  camConfig.pin_sscb_sda = SIOD_GPIO_NUM;
  camConfig.pin_sscb_scl = SIOC_GPIO_NUM;
  camConfig.pin_pwdn = PWDN_GPIO_NUM;
  camConfig.pin_reset = RESET_GPIO_NUM;
  camConfig.xclk_freq_hz = 20000000;           // ⚙️ fréquence double → capture plus nette
  camConfig.pixel_format = PIXFORMAT_GRAYSCALE;
  camConfig.frame_size = FRAMESIZE_QVGA;
  camConfig.jpeg_quality = 10;
  camConfig.fb_count = 1;

  if (esp_camera_init(&camConfig) != ESP_OK) ESP.restart();

  sensor_t *s = esp_camera_sensor_get();
  s->set_framesize(s, FRAMESIZE_QVGA);
  s->set_brightness(s, 1);
  s->set_contrast(s, 2);
  s->set_saturation(s, -1);
  s->set_gainceiling(s, (gainceiling_t)2);
  s->set_exposure_ctrl(s, 1);
  s->set_aec2(s, 1);
  s->set_gain_ctrl(s, 1);
  s->set_whitebal(s, 1);
  s->set_awb_gain(s, 1);
  s->set_wb_mode(s, 0);
  s->set_lenc(s, 1);
  s->set_sharpness(s, 2);
  s->set_special_effect(s, 0);
  s->set_hmirror(s, 1);     // 🔁 miroir horizontal (utile pour lecture écran)
  s->set_vflip(s, 1);       // 🔁 image droite
  s->set_aec_value(s, 600); // 📸 exposition manuelle
  /* ================================================ */

  xTaskCreatePinnedToCore(
      QRCodeReader,
      "QRCodeReader_Task",
      10000,
      NULL,
      1,
      &QRCodeReader_Task,
      0);
}

/* ________________________________________________________________________________ Test Firebase */
void testFirebaseConnection() {
  if (!Firebase.RTDB.get(&fbdo, "/")) firebaseReady = false;
}

/* ________________________________________________________________________________ LOOP */
void loop() {
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 30000) {
    lastCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      firebaseReady = false;
      WiFi.reconnect();
    } else if (!firebaseReady && Firebase.ready()) firebaseReady = true;
  }
  delay(1000);
}

/* ________________________________________________________________________________ QRCodeReader Task */
void QRCodeReader(void *pvParameters) {
  while (1) {
    q = quirc_new();
    if (!q) { 
      vTaskDelay(100 / portTICK_PERIOD_MS); 
      continue; 
    }

    // 🔦 Allume brièvement la LED avant capture
    digitalWrite(2, HIGH);
    vTaskDelay(100 / portTICK_PERIOD_MS); // ← Utiliser vTaskDelay au lieu de delay
    fb = esp_camera_fb_get();

    if (!fb) { 
      quirc_destroy(q); 
      vTaskDelay(1000 / portTICK_PERIOD_MS); 
      continue; 
    }

    quirc_resize(q, fb->width, fb->height);
    image = quirc_begin(q, NULL, NULL);
    memcpy(image, fb->buf, fb->len);

    /* 🧠 Nettoyage d'image : binarisation pour améliorer le contraste */
    for (int i = 0; i < fb->len; i++) {
      image[i] = (image[i] > 140) ? 255 : 0;
    }
    
    quirc_end(q);
    int count = quirc_count(q);

    if (count > 0) {
      quirc_extract(q, 0, &code);
      err = quirc_decode(&code, &data);
      if (!err) {
        dumpData(&data);
        digitalWrite(2, LOW);
        if (firebaseReady && Firebase.ready() && WiFi.status() == WL_CONNECTED)
          checkCINInFirebase(QRCodeResult);
      }
    }

    esp_camera_fb_return(fb);
    fb = NULL;
    image = NULL;
    quirc_destroy(q);
    
    // ⚠️ IMPORTANT: Donner du temps au watchdog
    vTaskDelay(500 / portTICK_PERIOD_MS); // ← Ajouter ce délai
  }
}

/* ________________________________________________________________________________ Affichage du contenu QR */
void dumpData(const struct quirc_data *data) {
  QRCodeResult = (const char *)data->payload;
  extractCINFromPayload(QRCodeResult);
}

/* ________________________________________________________________________________ Extraction CIN */
void extractCINFromPayload(String payload) {
  if (payload.indexOf("CIN:") != -1) {
    int start = payload.indexOf("CIN:") + 4;
    int end = payload.indexOf("|", start);
    if (end == -1) end = payload.length();
    QRCodeResult = payload.substring(start, end);
  }
}

/* ________________________________________________________________________________ Vérification Firebase */
void checkCINInFirebase(String cin) {
  String path = "/utilisateurs/utilisateurs";
  if (Firebase.RTDB.get(&fbdo, path)) searchUserByCIN(path, cin);
  else if (fbdo.httpCode() == 401) firebaseReady = false;
}

/* ________________________________________________________________________________ Recherche CIN */
void searchUserByCIN(String basePath, String targetCIN) {
  bool cinFound = false;
  if (Firebase.RTDB.get(&fbdo, basePath)) {
    FirebaseJson *json = fbdo.jsonObjectPtr();
    if (json) {
      size_t count = json->iteratorBegin();
      String key, value = ""; int type = 0;
      for (size_t i = 0; i < count; i++) {
        json->iteratorGet(i, type, key, value);
        if (type == FirebaseJson::JSON_OBJECT) {
          String userCINPath = basePath + "/" + key + "/cin";
          if (Firebase.RTDB.getString(&fbdo, userCINPath)) {
            String userCIN = fbdo.stringData();
            if (userCIN == targetCIN) {
              cinFound = true;
              displayUserDetails(basePath, key);
              break;
            }
          }
        }
        delay(10);
      }
      json->iteratorEnd();
    }
    Serial.println(cinFound ? "1" : "0");
  }
  
}

/* ________________________________________________________________________________ Détails utilisateur */
void displayUserDetails(String basePath, String userKey) {
  String userPath = basePath + "/" + userKey;
  readAndDisplay(userPath + "/nom", "Nom");
  readAndDisplay(userPath + "/prenom", "Prénom");
  readAndDisplay(userPath + "/cin", "CIN");
  readAndDisplay(userPath + "/classe", "Classe");
  readAndDisplay(userPath + "/carte", "Carte");
}

/* ________________________________________________________________________________ Lecture champ */
void readAndDisplay(String path, String fieldName) {
  if (Firebase.RTDB.getString(&fbdo, path)) {
    // OK (affichage désactivé)
  }
  delay(100);
}
