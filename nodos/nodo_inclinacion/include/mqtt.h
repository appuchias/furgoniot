#ifndef MQTT_H
#define MQTT_H

#include <stdint.h>

namespace mqtt {

// Último valor recibido de un topic subscrito
struct Dato {
  volatile float valor;
  volatile uint32_t recibido;  // millis() de la última recepción (0 = nunca)

  // Hay un valor recibido y no ha caducado
  bool valido() const;
};

// Datos para la pantalla
extern Dato tempInterior;
extern Dato tempExterior;

void begin();
// No bloquea: la conexión TCP/MQTT se hace en la tarea interna de espMqttClient.
// Publica tiltX (longitudinal) y tiltY (lateral) cada PUBLISH_INTERVAL_MS.
void loop(float tiltX, float tiltY);
bool connected();

} // namespace mqtt

#endif // MQTT_H
