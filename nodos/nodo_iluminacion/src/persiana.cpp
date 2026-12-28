// persiana.cpp — Máquina de estados da persiana
//
// Estados: PARADO (inicial), ABRINDO, PECHANDO.
//
// As ordes chegan dende mqtt.cpp (persiana::abrir/pechar/parar) ou dende
// os botóns físicos; os finais de carreira forzan a parada ao chegar ao
// final de carreira. Toda a lóxica de movemento vive aquí: mqtt.cpp só
// traduce mensaxes MQTT a ordes, e main.cpp só chama begin() e loop().

#include "persiana.h"

#include "config.h"

namespace persiana {

namespace {

// ---- Constantes ----

// Antirrebote dos botóns e dos finais de carreira (ms)
const uint32_t DEBOUNCE_MS = 30;

// Nivel lóxico que activa unha entrada (botón / fin de carreira).
// Configurable en config.h mediante ENTRADA_ACTIVO_LEVEL.
const uint8_t NIVEL_ACTIVO = ENTRADA_ACTIVO_LEVEL;

// Pausa de protección antes de invertir o sentido do motor (config.h)
const uint32_t PAUSA_MS = PAUSA_INVERSA_MS;

// ---- Tipos privados ----

enum class Evento : uint8_t {
  ABRIR_MQTT,    // mensaxe MQTT "abrir"
  PECHAR_MQTT,   // mensaxe MQTT "pechar"
  PARAR_MQTT,    // mensaxe MQTT "parar"
  BOTON_ABRIR,   // pulsación do botón de abrir
  BOTON_PECHAR,  // pulsación do botón de pechar
  FC_ABERTO,     // activouse o final de carreira de abertura
  FC_PECHADO     // activouse o final de carreira de peche
};

enum class Direccion : uint8_t { NINGUNHA, ABRIR, PECHAR };

// ---- Estado interno ----

Estado estadoActual = Estado::PARADO;

// Reinicio de sentido pendente durante a pausa de protección
Direccion pendente = Direccion::NINGUNHA;
uint32_t finPausaMs = 0;

// Entrada dixital con antirrebote
struct Entrada {
  bool activo;       // nivel estable actual (true = activada)
  uint32_t tCambio;  // momento do último cambio estable
};

Entrada entBotonAbrir  = {false, 0};
Entrada entBotonPechar = {false, 0};
Entrada entFcAberto    = {false, 0};
Entrada entFcPechado   = {false, 0};

// ---- Control dos relés do motor ----

void rele(uint8_t pin, bool activar) {
  digitalWrite(pin, activar ? RELE_ON_LEVEL : RELE_OFF_LEVEL);
}

void motorParar() {
  rele(ABRIR_RELE_PIN, false);
  rele(PECHAR_RELE_PIN, false);
}

void motorAbrir() {
  rele(PECHAR_RELE_PIN, false);  // interbloqueo: nunca os dous relés á vez
  rele(ABRIR_RELE_PIN, true);
}

void motorPechar() {
  rele(ABRIR_RELE_PIN, false);   // interbloqueo: nunca os dous relés á vez
  rele(PECHAR_RELE_PIN, true);
}

// ---- Lectura das entradas ----

// Devolve o nivel estable (con antirrebote) dunha entrada
bool lerEstable(Entrada& e, uint8_t pin) {
  bool bruto = (digitalRead(pin) == NIVEL_ACTIVO);
  if (bruto != e.activo && millis() - e.tCambio >= DEBOUNCE_MS) {
    e.activo = bruto;
    e.tCambio = millis();
  }
  return e.activo;
}

// Devolve true unha única vez por pulsación (no flanco de activación)
bool botonPulsado(Entrada& e, uint8_t pin) {
  bool antes = e.activo;
  bool agora = lerEstable(e, pin);
  return agora && !antes;
}

// ---- Textos ----

const char* textoEstado(Estado e) {
  switch (e) {
    case Estado::ABRINDO:  return "ABRINDO";
    case Estado::PECHANDO: return "PECHANDO";
    case Estado::PARADO:   return "PARADO";
  }
  return "PARADO";
}

// ---- Máquina de estados ----

void aplicarMotor(Estado e) {
  switch (e) {
    case Estado::ABRINDO:  motorAbrir();  break;
    case Estado::PECHANDO: motorPechar(); break;
    case Estado::PARADO:   motorParar();  break;
  }
}

void cambiarEstado(Estado novo) {
  if (novo == estadoActual) return;

  // Non arrincar cara a un final de carreira no que xa está a persiana
  if (novo == Estado::ABRINDO  && lerEstable(entFcAberto,  ABERTO_FC_PIN))  return;
  if (novo == Estado::PECHANDO && lerEstable(entFcPechado, PECHADO_FC_PIN)) return;

  Serial.printf("[PERSIANA] %s -> %s\n", textoEstado(estadoActual), textoEstado(novo));

  Estado anterior = estadoActual;
  estadoActual = novo;
  pendente = Direccion::NINGUNHA;

  if (novo == Estado::PARADO) {
    motorParar();
    return;
  }

  // Se se invirte o sentido en marcha (ABRINDO <-> PECHANDO), detense o
  // motor un instante antes de arrincar na nova dirección para protexer
  // os relés e o motor. Con PAUSA_INVERSA_MS = 0 en config.h desactívase.
  if (anterior != Estado::PARADO && PAUSA_MS > 0) {
    motorParar();
    pendente = (novo == Estado::ABRINDO) ? Direccion::ABRIR : Direccion::PECHAR;
    finPausaMs = millis() + PAUSA_MS;
  } else {
    aplicarMotor(novo);
  }
}

// Táboa de transicións: (estado actual, evento) -> novo estado
//
//   PARADO   + abrir (MQTT ou botón)          -> ABRINDO
//   PARADO   + pechar (MQTT ou botón)         -> PECHANDO
//   ABRINDO  + parar (MQTT)                   -> PARADO
//   ABRINDO  + fin de carreira de apertura    -> PARADO
//   ABRINDO  + botón de pechar                -> PARADO
//   ABRINDO  + pechar (MQTT)                  -> PECHANDO
//   PECHANDO + parar (MQTT)                   -> PARADO
//   PECHANDO + fin de carreira de peche       -> PARADO
//   PECHANDO + botón de abrir                 -> PARADO
//   PECHANDO + abrir (MQTT)                   -> ABRINDO
void procesar(Evento ev) {
  switch (estadoActual) {
    case Estado::PARADO:
      if (ev == Evento::ABRIR_MQTT || ev == Evento::BOTON_ABRIR) {
        cambiarEstado(Estado::ABRINDO);
      } else if (ev == Evento::PECHAR_MQTT || ev == Evento::BOTON_PECHAR) {
        cambiarEstado(Estado::PECHANDO);
      }
      break;

    case Estado::ABRINDO:
      if (ev == Evento::PARAR_MQTT || ev == Evento::FC_ABERTO ||
          ev == Evento::BOTON_PECHAR) {
        cambiarEstado(Estado::PARADO);
      } else if (ev == Evento::PECHAR_MQTT) {
        cambiarEstado(Estado::PECHANDO);  // inversión directa por MQTT
      }
      // ABRIR_MQTT / BOTON_ABRIR: non cambian nada (xa estamos abrindo)
      break;

    case Estado::PECHANDO:
      if (ev == Evento::PARAR_MQTT || ev == Evento::FC_PECHADO ||
          ev == Evento::BOTON_ABRIR) {
        cambiarEstado(Estado::PARADO);
      } else if (ev == Evento::ABRIR_MQTT) {
        cambiarEstado(Estado::ABRINDO);   // inversión directa por MQTT
      }
      break;
  }
}

} // namespace

// ---- API pública ----

void abrir()  { procesar(Evento::ABRIR_MQTT); }
void pechar() { procesar(Evento::PECHAR_MQTT); }
void parar()  { procesar(Evento::PARAR_MQTT); }

Estado estado() { return estadoActual; }

const char* estadoTexto() { return textoEstado(estadoActual); }

void begin() {
  // Escribe o nivel de repouso ANTES de configurar o pin como saída para
  // que os relés non dean un pulso ao arrincar a placa.
  digitalWrite(ABRIR_RELE_PIN, RELE_OFF_LEVEL);
  digitalWrite(PECHAR_RELE_PIN, RELE_OFF_LEVEL);
  pinMode(ABRIR_RELE_PIN, OUTPUT);
  pinMode(PECHAR_RELE_PIN, OUTPUT);

  // Botóns e finais de carreira. Con ENTRADA_ACTIVO_LEVEL LOW úsase a
  // resistencia de pull-up interna (a entrada actívase ao ir a GND).
  const uint8_t modoEntrada = (NIVEL_ACTIVO == LOW) ? INPUT_PULLUP : INPUT;
  pinMode(ABRIR_BOTON_PIN,  modoEntrada);
  pinMode(PECHAR_BOTON_PIN, modoEntrada);
  pinMode(ABERTO_FC_PIN,    modoEntrada);
  pinMode(PECHADO_FC_PIN,   modoEntrada);

  estadoActual = Estado::PARADO;
  pendente = Direccion::NINGUNHA;
  motorParar();

  Serial.println("[PERSIANA] Lista. Estado inicial: PARADO");
}

void loop() {
  // 1. Se rematou a pausa de protección, executa o reinicio de sentido pendente
  if (pendente != Direccion::NINGUNHA && (int32_t)(millis() - finPausaMs) >= 0) {
    Direccion d = pendente;
    pendente = Direccion::NINGUNHA;
    if (d == Direccion::ABRIR)  motorAbrir();
    if (d == Direccion::PECHAR) motorPechar();
  }

  // 2. Botóns: evento só no instante da pulsación (flanco con antirrebote)
  if (botonPulsado(entBotonAbrir, ABRIR_BOTON_PIN))   procesar(Evento::BOTON_ABRIR);
  if (botonPulsado(entBotonPechar, PECHAR_BOTON_PIN)) procesar(Evento::BOTON_PECHAR);

  // 3. Finais de carreira: evento mentres estea activado o final
  if (lerEstable(entFcAberto, ABERTO_FC_PIN))   procesar(Evento::FC_ABERTO);
  if (lerEstable(entFcPechado, PECHADO_FC_PIN)) procesar(Evento::FC_PECHADO);
}

} // namespace persiana