#include <Arduino.h>
#include <WiFi.h>
#include <espMqttClient.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "mqtt.h"

mqtt::Dato mqtt::tempInterior = {0.0f, 0};
mqtt::Dato mqtt::tempExterior = {0.0f, 0};

bool mqtt::Dato::valido() const {
  uint32_t t = recibido;
  return t != 0 && millis() - t < DATA_STALE_MS;
}

namespace {

// La conexión (bloqueante) se hace en la tarea interna de la librería, así
// el loop principal sigue refrescando la pantalla mientras tanto.
// Los callbacks se ejecutan también en esa tarea.
espMqttClient client;

struct Broker {
  const char* nome;
  const char* host;
  uint16_t port;
};

// Orden de preferencia: primero edge, después cloudlet y por último el
// broker público de Mosquitto
const Broker BROKERS[] = {
  {"edge", MQTT_EDGE_HOST, MQTT_EDGE_PORT},
  {"cloudlet", MQTT_CLOUDLET_HOST, MQTT_CLOUDLET_PORT},
  {"publico", MQTT_PUBLIC_HOST, MQTT_PUBLIC_PORT},
};
const size_t NUM_BROKERS = sizeof(BROKERS) / sizeof(BROKERS[0]);

size_t brokerIdx = 0;
volatile int intentos = 0;  // intentos fallidos seguidos contra el broker actual
uint32_t lastAttempt = 0;
uint32_t lastPublish = 0;

// Topics subscritos y dónde se guarda su valor
struct Subscripcion {
  const char* topic;
  mqtt::Dato* dato;
};
const Subscripcion SUBS[] = {
  {MQTT_TOPIC_SUB_TEMP_INT, &mqtt::tempInterior},
  {MQTT_TOPIC_SUB_TEMP_EXT, &mqtt::tempExterior},
};

// ID único por placa, basado en la MAC. espMqttClient guarda el puntero,
// así que el buffer tiene que ser persistente.
char clientIdBuf[32];

void onConnect(bool sessionPresent) {
  (void)sessionPresent;
  intentos = 0;
  Serial.printf("[MQTT] Conectado a %s\r\n", BROKERS[brokerIdx].nome);
  for (const Subscripcion& s : SUBS) {
    client.subscribe(s.topic, 0);
    Serial.printf("[MQTT] Subscrito a '%s'\r\n", s.topic);
  }
}

void onDisconnect(espMqttClientTypes::DisconnectReason reason) {
  Serial.printf("[MQTT] Desconectado de %s (%s)\r\n", BROKERS[brokerIdx].nome,
                espMqttClientTypes::disconnectReasonToString(reason));
}

void onMessage(const espMqttClientTypes::MessageProperties& props, const char* topic,
               const uint8_t* payload, size_t len, size_t index, size_t total) {
  (void)props;
  // Los valores son números cortos: ignorar mensajes fragmentados
  if (index != 0 || len != total) return;

  char buf[16];
  size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
  memcpy(buf, payload, n);
  buf[n] = '\0';
  Serial.printf("[MQTT] Recibido en '%s': %s\r\n", topic, buf);

  for (const Subscripcion& s : SUBS) {
    if (strcmp(topic, s.topic) != 0) continue;
    char* end;
    float v = strtof(buf, &end);
    if (end == buf || isnan(v)) {
      Serial.println("[MQTT] Valor no numérico, se ignora");
      return;
    }
    s.dato->valor = v;
    uint32_t now = millis();
    s.dato->recibido = now ? now : 1;  // 0 está reservado para "nunca"
    return;
  }
}

void publishFloat(const char* topic, float v) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%.1f", v);
  if (client.publish(topic, 0, false, buf)) {
    Serial.printf("[MQTT] Publicado en '%s': %s\r\n", topic, buf);
  } else {
    Serial.printf("[MQTT] No se pudo publicar en '%s'\r\n", topic);
  }
}

// Lanza un intento de conexión (no bloquea). Tras MQTT_RETRIES_PER_BROKER
// fallos seguidos pasa al siguiente broker, y después del último vuelve al
// primero (edge).
void tryConnect() {
  if (intentos >= MQTT_RETRIES_PER_BROKER) {
    size_t sig = (brokerIdx + 1) % NUM_BROKERS;
    Serial.printf("[MQTT] Broker %s no disponible, probando con %s\r\n",
                  BROKERS[brokerIdx].nome, BROKERS[sig].nome);
    brokerIdx = sig;
    intentos = 0;
  }
  const Broker& b = BROKERS[brokerIdx];
  intentos = intentos + 1;
  Serial.printf("[MQTT] Conectando con %s (%s:%u), intento %d/%d\r\n", b.nome, b.host, b.port,
                (int)intentos, MQTT_RETRIES_PER_BROKER);
  client.setServer(b.host, b.port);
  client.connect();
}

} // namespace

bool mqtt::connected() { return client.connected(); }

void mqtt::begin() {
  snprintf(clientIdBuf, sizeof(clientIdBuf), "furgoniot-%s", WiFi.macAddress().c_str());
  client.setClientId(clientIdBuf);
  client.onConnect(onConnect);
  client.onDisconnect(onDisconnect);
  client.onMessage(onMessage);
  lastPublish = millis();

  Serial.printf("[MQTT] Broker edge: %s:%d\r\n", MQTT_EDGE_HOST, MQTT_EDGE_PORT);
  Serial.printf("[MQTT] Broker cloudlet (fallback): %s:%d\r\n", MQTT_CLOUDLET_HOST,
                MQTT_CLOUDLET_PORT);
  Serial.printf("[MQTT] Broker público (fallback): %s:%d\r\n", MQTT_PUBLIC_HOST,
                MQTT_PUBLIC_PORT);
}

void mqtt::loop(float tiltX, float tiltY) {
  if (WiFi.status() != WL_CONNECTED) return;
  uint32_t now = millis();

  if (client.disconnected()) {
    // Primer intento inmediato; los siguientes, espaciados
    if (intentos == 0 || now - lastAttempt >= MQTT_RETRY_DELAY_MS) {
      lastAttempt = now;
      tryConnect();
    }
    return;
  }
  if (!client.connected()) return;  // conectando / desconectando

  if (now - lastPublish >= PUBLISH_INTERVAL_MS) {
    lastPublish = now;
    publishFloat(MQTT_TOPIC_PUB_TILTX, tiltX);
    publishFloat(MQTT_TOPIC_PUB_TILTY, tiltY);
  }
}
