#ifndef COMMON_H
#define COMMON_H

// Brokers MQTT. O nodo intenta primeiro o do dispositivo edge e, se falla,
// recorre ao do cloudlet. Pódense sobrescribir por nodo con build_flags
// (p.ex. -DMQTT_EDGE_HOST=\"192.168.1.50\").

// Broker do dispositivo edge (preferente)
#ifndef MQTT_EDGE_HOST
#define MQTT_EDGE_HOST "10.0.0.235"
#endif
#ifndef MQTT_EDGE_PORT
#define MQTT_EDGE_PORT 1883
#endif

// Broker do cloudlet (fallback)
#ifndef MQTT_CLOUDLET_HOST
#define MQTT_CLOUDLET_HOST "192.168.1.139"
#endif
#ifndef MQTT_CLOUDLET_PORT
#define MQTT_CLOUDLET_PORT 1883
#endif

// Broker público de Mosquitto (último recurso, tras o cloudlet).
// Sen cifrar nin autenticar: calquera pode ler e publicar nos topics.
#ifndef MQTT_PUBLIC_HOST
#define MQTT_PUBLIC_HOST "test.mosquitto.org"
#endif
#ifndef MQTT_PUBLIC_PORT
#define MQTT_PUBLIC_PORT 1883
#endif

// Intentos de conexión contra cada broker antes de pasar ao seguinte
#define MQTT_RETRIES_PER_BROKER 3
// Espera entre intentos fallidos (ms)
#define MQTT_RETRY_DELAY_MS 2000UL

#define MQTT_PREFIX "furgoniot/"

// LED integrado da FireBeetle 2 ESP32-S3 (D13)
#define LED_PIN 21

#endif // COMMON_H
