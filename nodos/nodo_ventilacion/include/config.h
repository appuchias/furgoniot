#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

#define NODO_ID "ventilacion"

// Topic de envío de datos
#define MQTT_SUBTOPIC_PUB_TEMP "/temp"
#define MQTT_SUBTOPIC_PUB_HUM "/hum"

// Topic de subscrición para controlar o LED integrado
#define MQTT_SUBTOPIC_LED "/set/testled"
//Topic de subscrición para controlar o ventilador
#define MQTT_SUBTOPIC_VENTILADOR "/set/ventilador"

// Topics MQTT completos (concatenación de topic y subtopic)
#define MQTT_TOPIC_LED MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_LED
#define MQTT_TOPIC_PUB_TEMP MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_PUB_TEMP
#define MQTT_TOPIC_PUB_HUM MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_PUB_HUM
#define MQTT_TOPIC_VENTILADOR MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_VENTILADOR

// Cadenda de publicación: 1 minuto
// #define PUBLISH_INTERVAL_MS 60000UL
#define PUBLISH_INTERVAL_MS 60000UL

//Configuración pin e tipo de sensor de temperatura e humidade
#define DHT_PIN D7 // IO09
#define DHT_TYPE DHT11

#define RELE_PIN D6
#define RELE_ON_LEVEL HIGH
#define RELE_OFF_LEVEL (RELE_ON_LEVEL == HIGH ? LOW : HIGH)

#endif // CONFIG_H
