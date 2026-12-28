#ifndef PERSIANA_H
#define PERSIANA_H

#include <Arduino.h>

namespace persiana {

// Estados da máquina de estados
enum class Estado : uint8_t {
  PARADO,    // motor detido (estado inicial)
  ABRINDO,   // motor en marcha cara á abertura
  PECHANDO   // motor en marcha cara ao peche
};

// Configura os pins e deixa a persiana en PARADO. Chamar en setup().
void begin();

// Executa a máquina de estados: le botóns e finais de carreira e goberna
// os relés do motor. Chamar en cada volta de loop(), sempre en primeiro lugar.
void loop();

// Ordes externas (para mqtt.cpp ou outros módulos). Cada orde interprétase
// segundo o estado actual mediante a táboa de transicións de persiana.cpp.
void abrir();
void pechar();
void parar();

// Estado actual, para poder publicalo nun futuro por MQTT ou usalo no debug
Estado estado();
const char* estadoTexto();  // "PARADO" / "ABRINDO" / "PECHANDO"

} // namespace persiana

#endif // PERSIANA_H