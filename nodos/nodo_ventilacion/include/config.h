#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

// Topic de envío de datos
#define MQTT_SUBTOPIC_PUB "ventilacion/testout"

// Topic de subscrición para controlar o LED integrado
#define MQTT_SUBTOPIC_LED "ventilacion/testled"


// Topics MQTT completos (concatenación de topic y subtopic)
#define MQTT_TOPIC_LED MQTT_PREFIX MQTT_SUBTOPIC_LED
#define MQTT_TOPIC_PUB MQTT_PREFIX MQTT_SUBTOPIC_PUB

// Cadenda de publicación: 1 minuto
// #define PUBLISH_INTERVAL_MS 60000UL
#define PUBLISH_INTERVAL_MS 60000UL

//Configuración pin e tipo de sensor de temperatura e humidade
#define DHT_PIN D7 // IO09
#define DHT_TYPE DHT11

#endif // CONFIG_H
