#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

#define NODO_ID "inclinacion"

// ---------------- Publicación ----------------
// Ejes del vehículo: X hacia el morro, Y hacia la izquierda, Z hacia arriba.
// Cada valor es el ángulo (grados) del eje respecto a la horizontal:
// furgoniot/inclinacion/tiltx  longitudinal (+ = morro más alto)
// furgoniot/inclinacion/tilty  lateral (+ = lado izquierdo más alto)
#define MQTT_SUBTOPIC_PUB_TILTX "/tiltx"
#define MQTT_SUBTOPIC_PUB_TILTY "/tilty"

#define MQTT_TOPIC_PUB_TILTX MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_PUB_TILTX
#define MQTT_TOPIC_PUB_TILTY MQTT_PREFIX NODO_ID MQTT_SUBTOPIC_PUB_TILTY

// Cadencia de publicación
#define PUBLISH_INTERVAL_MS 10000UL

// ---------------- Subscripción (datos para la pantalla) ----------------
// Topics publicados por otros nodos: furgoniot/<nodo>/<magnitud>
#define MQTT_TOPIC_SUB_TEMP_INT MQTT_PREFIX "ventilacion/temp"
#define MQTT_TOPIC_SUB_TEMP_EXT MQTT_PREFIX "exterior/temp"

// Un dato recibido se considera caducado (se muestra "--.-") si no se
// actualiza en este tiempo. Los nodos publican cada minuto.
#define DATA_STALE_MS (3 * 60000UL)

// Reintento de conexión WiFi si se pierde (ms)
#define WIFI_RETRY_MS 15000UL

#endif // CONFIG_H
