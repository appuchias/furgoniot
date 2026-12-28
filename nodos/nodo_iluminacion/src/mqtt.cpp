#include <WiFi.h>
#include <PubSubClient.h>
#include <cstring>

#include "config.h"
#include "mqtt.h"
#include "sensors.h"

namespace {

WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastPublish = 0;

// O payload chega como bytes; convertémolo a texto e normalizámolo
String payloadToString(byte* payload, unsigned int length) {
  String texto;
  texto.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    texto += (char)payload[i];
  }
  texto.trim();
  texto.toLowerCase();
  return texto;
}

void setLed(bool encendido) {
  digitalWrite(LED_PIN, encendido ? HIGH : LOW);
}

void abrir () {
  digitalWrite(PECHAR_RELE_PIN, RELE_OFF_LEVEL);
  digitalWrite(ABRIR_RELE_PIN, RELE_ON_LEVEL);
}

void pechar () {
  digitalWrite(ABRIR_RELE_PIN, RELE_OFF_LEVEL);
  digitalWrite(PECHAR_RELE_PIN, RELE_ON_LEVEL);
}

void parar () {
  digitalWrite(PECHAR_RELE_PIN, RELE_OFF_LEVEL);
  digitalWrite(ABRIR_RELE_PIN, RELE_OFF_LEVEL);
}

// Chamado cada vez que chega un mensaxe a algún topic subscrito
void onMessage(char* topic, byte* payload, unsigned int length) {
  String comando = payloadToString(payload, length);

  Serial.printf("[MQTT] Recibido en '%s': %s\n", topic, comando.c_str());

    // Control dos reles da persiana
  if (strcmp(topic, MQTT_TOPIC_PERSIANA) == 0) {
    if (comando == "abrir") {
      abrir();
      Serial.println("[MQTT] Abrir persiana");
    } else if (comando == "pechar") {
      pechar();
      Serial.println("[MQTT] Pechar persiana");
    } else if (comando == "parar") {
      parar();
      Serial.println("[MQTT] Parar persiana");
    } else {
      Serial.println("[MQTT] Comando non recoñecido: usa 'abrir', 'pechar' ou 'parar'");
    }
    return;
  }

  if (strcmp(topic, MQTT_TOPIC_LED) == 0) {
    if (comando == "on") {
      setLed(true);
      Serial.println("[MQTT] LED integrado ON");
    } else if (comando == "off") {
      setLed(false);
      Serial.println("[MQTT] LED integrado OFF");
    } else {
      Serial.println("[MQTT] Comando non recoñecido (usa 'on' ou 'off')");
    }
  }
}

// ID único por placa, baseado na MAC, para non colidir con outros clientes
String clientId() {
  return "furgoniot-" + WiFi.macAddress();
}

struct Broker {
  const char* nome;
  const char* host;
  uint16_t port;
};

// Orde de preferencia: primeiro edge, despois cloudlet (fallback)
const Broker BROKERS[] = {
  {"edge", MQTT_EDGE_HOST, MQTT_EDGE_PORT},
  {"cloudlet", MQTT_CLOUDLET_HOST, MQTT_CLOUDLET_PORT},
};
const size_t NUM_BROKERS = sizeof(BROKERS) / sizeof(BROKERS[0]);

// Broker ao que estamos conectados (ou o último intentado)
const Broker* brokerActual = nullptr;

bool tryConnect(const Broker& broker) {
  client.setServer(broker.host, broker.port);

  for (int intento = 1; intento <= MQTT_RETRIES_PER_BROKER; intento++) {
    Serial.printf("[MQTT] Conectando con %s (%s:%u), intento %d/%d... ",
                  broker.nome, broker.host, broker.port, intento, MQTT_RETRIES_PER_BROKER);

    if (client.connect(clientId().c_str())) {
      Serial.println("OK");
      return true;
    }

    Serial.printf("fallou (code %d)\n", client.state());
    if (intento < MQTT_RETRIES_PER_BROKER) delay(MQTT_RETRY_DELAY_MS);
  }
  return false;
}

// Percorre os brokers en orde de preferencia. Se ningún responde, volve
// para que o loop principal poida comprobar o WiFi e reintentar despois.
void reconnect() {
  for (size_t i = 0; i < NUM_BROKERS; i++) {
    brokerActual = &BROKERS[i];
    if (tryConnect(*brokerActual)) {
      client.subscribe(MQTT_TOPIC_LED);
      Serial.printf("[MQTT] Subscrito a '%s' en %s\n", MQTT_TOPIC_LED, brokerActual->nome);
      client.subscribe(MQTT_TOPIC_PERSIANA);
      Serial.printf("[MQTT] Subscrito a '%s' en %s\n", MQTT_TOPIC_PERSIANA, brokerActual->nome);
      return;
    }
    if (i + 1 < NUM_BROKERS) {
      Serial.printf("[MQTT] Broker %s non dispoñible, probando con %s\n",
                    brokerActual->nome, BROKERS[i + 1].nome);
    }
  }

  brokerActual = nullptr;
  Serial.printf("[MQTT] Ningún broker dispoñible. Reintentando en %lu ms...\n",
                MQTT_RETRY_DELAY_MS);
  delay(MQTT_RETRY_DELAY_MS);
}

} // namespace

void mqtt::begin() {
  client.setCallback(onMessage);
  lastPublish = millis();

  Serial.printf("[MQTT] Broker edge: %s:%d\n", MQTT_EDGE_HOST, MQTT_EDGE_PORT);
  Serial.printf("[MQTT] Broker cloudlet (fallback): %s:%d\n",
                MQTT_CLOUDLET_HOST, MQTT_CLOUDLET_PORT);
}

void mqtt::loop() {
  if (!client.connected()) {
    reconnect();
    if (!client.connected()) return;
  }

  // Mantén viva a conexión e procesa mensaxes entrantes
  client.loop();

  if (millis() - lastPublish >= PUBLISH_INTERVAL_MS) {
    lastPublish = millis();

    String payload_lux = String(lux_smooth, 1);
    if (client.publish(MQTT_TOPIC_PUB_LUX, payload_lux.c_str())) {
      Serial.printf("[MQTT] Publicado en '%s': %s\n", MQTT_TOPIC_PUB_LUX, payload_lux.c_str());
    } else {
      Serial.println("[MQTT] Non se puido publicar lux");
    }

    String payload_pos = String(pos, 1);
    if (client.publish(MQTT_TOPIC_PUB_POS, payload_pos.c_str())) {
      Serial.printf("[MQTT] Publicado en '%s': %s\n", MQTT_TOPIC_PUB_POS, payload_hum.c_str());
    } else {
      Serial.println("[MQTT] Non se puido publicar posición");
    }
  }
}
