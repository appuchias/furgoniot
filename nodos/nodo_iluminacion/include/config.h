#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

#define NODO_ID "iluminacion"

// Topic de envío de datos
#define MQTT_PUB_PATH_LUX "/lux"
#define MQTT_PUB_PATH_POS "/pos"

// Topic de subscrición para controlar o LED integrado
#define MQTT_SUB_PATH_LED "/set/testled"
//Topic de subscrición para abrir, pechar ou deter a persiana
#define MQTT_SUB_PATH_PERSIANA "/set/persiana"

// Topics MQTT completos (concatenación de topic y subtopic)
#define MQTT_TOPIC_LED MQTT_PREFIX NODO_ID MQTT_SUB_PATH_LED
#define MQTT_TOPIC_PERSIANA MQTT_PREFIX NODO_ID MQTT_SUB_PATH_PERSIANA
#define MQTT_TOPIC_PUB_LUX MQTT_PREFIX NODO_ID MQTT_PUB_PATH_LUX
#define MQTT_TOPIC_PUB_POS MQTT_PREFIX NODO_ID MQTT_PUB_PATH_POS


// Cadenda de publicación: 1 minuto
// #define PUBLISH_INTERVAL_MS 60000UL
#define PUBLISH_INTERVAL_MS 60000UL

//Periódo de lectura do sensor de iluminación
#define LUX_INTERVAL 1000UL // 1 segundo

//Periódo de lectura do sensor GPS
#define POS_INTERVAL 10000UL // 10 segundos

//Configuración pines
#define ABRIR_RELE_PIN D9 // Pin que activa motor apertura persiana
#define PECHAR_RELE_PIN D7 // Pin que activa motor peche persiana
#define PECHAR_BOTON_PIN D6 // Pin que recibe sinal peche persiana
#define ABRIR_BOTON_PIN D5 // Pin que recibe sinal apertura persiana
#define PECHADO_FC_PIN D3 // Pin que recibe sinal fin de carreira persiana pechada
#define ABERTO_FC_PIN D2 // Pin que recibe sinal fin de carreira persiana aberta
#define LUX_SCL_PIN SCL // Pin que envia sinal reloxo ó sensor de iluminación
#define LUX_SCA_PIN SCA // Pin que recibe sinal datos do sensor de iluminación
#define RELE_ON_LEVEL HIGH
#define RELE_OFF_LEVEL (RELE_ON_LEVEL == HIGH ? LOW : HIGH)

// Nivel activo das entradas dixitais (botóns e finais de carreira):
//   LOW  = actívanse ao conectarse a GND (úsase a pull-up interna; o habitual)
//   HIGH = actívanse ao conectarse a Vcc (precisan pull-down externa)
#define ENTRADA_ACTIVO_LEVEL LOW

// Pausa de protección (ms) antes de invertir o sentido do motor
// (ao pasar de abrir a pechar ou viceversa). Pon 0 para desactivala.
#define PAUSA_INVERSA_MS 300

#endif // CONFIG_H
