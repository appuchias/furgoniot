#include <WiFi.h>

#include "secrets.h"
#include "mqtt.h"
#include "config.h"
#include "persiana.h"
#include "sensors.h"

//inicialización de contador de control de lecturas luz
//e valores medidos e suavizados de lectura de sensor de luz
unsigned long luxlastReading = 0;
int lux = 0;
float lux_smooth = 0.0;
float alpha = 0.1;

//inicialización de contador de control de lecturas posición
//e valores de posición GPS
unsigned long poslastReading = 0;
String pos = "";

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Conectando a WiFi");
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi conectado. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Non se puido conectar ao WiFi. Reintentando...");
  }
}

void setup() {
  // A persiana inicialízase antes que nada para que os relés do motor
  // queden en repouso desde o primeiro momento.
  persiana::begin();
  digitalWrite(ABRIR_RELE_PIN, RELE_OFF_LEVEL);
  pinMode(ABRIR_RELE_PIN, OUTPUT);
  digitalWrite(PECHAR_RELE_PIN, RELE_OFF_LEVEL);
  pinMode(PECHAR_RELE_PIN, OUTPUT);
  Serial.begin(115200);

  unsigned long t0 = millis();
  while (!Serial && millis() - t0 < 2000) delay(10);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  connectWiFi();
  mqtt::begin();

  lux_smooth = lux_smooth; //TODO ler sensor iluminación
  pos = pos; //TODO ler GPS
}

void loop() {
  // A persiana compróbase sempre en primeiro lugar, con ou sen WiFi:
  // os botóns e os finais de carreira deben funcionar sempre.
  persiana::loop();
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
    return;
  }

  mqtt::loop();

  // Ler o sensor de iluminación cada vez que pase o tempo establecido
  if (millis() - luxlastReading >= LUX_INTERVAL) {
    luxlastReading = millis();
    lux = lux;//TODO ler o sensor de iluminación

    if (isnan(lux)) {
      Serial.println("Erro lendo o sensor de iluminación");
      return;
    }

    Serial.print("lux: ");
    Serial.print(lux);

    lux_smooth = lux_smooth + (lux - lux_smooth) * alpha;
  }

  if (millis() - poslastReading >= POS_INTERVAL) {
    poslastReading = millis();
    pos = pos; //TODO ler posición GPS
    Serial.print("posición: ");
    Serial.print(pos);
  }
}   
