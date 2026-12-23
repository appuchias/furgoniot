/*
 * Nivel de coche con MMA8452Q y OLED 128x32 (U8g2)
 *
 *  Pantalla:
 *   ┌──────────── 64 px ────────────────────────── 64 px ───────────┐
 *   │          -1.2°                             +0.8°              │
 *   │  ───────  [coche de frente] ──   ───── [coche de lado] ─────  │
 *   └───────────────────────────────────────────────────────────────┘
 *   Izquierda: inclinación lateral (alabeo / roll), coche visto de frente.
 *   Derecha:   inclinación longitudinal (cabeceo / pitch), coche visto de lado
 *              (morro hacia la derecha).
 *   Las líneas a ambos lados de cada coche se inclinan con el ángulo.
 *   Cuando el eje está nivelado, el número aparece en vídeo inverso.
 *
 *  Calibración: mantén pulsado el botón (CAL_BUTTON_PIN a GND) 2 s con el
 *  coche en una superficie nivelada. El offset se guarda en NVS.
 *
 *  Páginas: una pulsación corta del botón cambia de página:
 *   0. Inclinación (la de arriba)
 *   1. Temperatura interior y exterior, recibidas por MQTT
 *
 *  MQTT (ver config.h): publica en furgoniot/inclinacion/tiltx (= pitch, eje X
 *  hacia el morro) y furgoniot/inclinacion/tilty (= roll), y se subscribe a los topics de otros nodos para mostrarlos en pantalla.
 *
 *  Simulación (SIMULATE = 1, o el entorno *_sim de platformio.ini):
 *  no se usa el sensor. Los ángulos se mueven solos y además se pueden fijar
 *  por el monitor serie (115200, fin de línea LF o CRLF):
 *     -2.5 1.3   -> lateral = -2.5°, longitudinal = +1.3°
 *     r -2.5     -> sólo lateral (roll)
 *     p 1.3      -> sólo longitudinal (pitch)
 *     auto       -> vuelve a la animación automática
 *     n          -> página siguiente
 */

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Preferences.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "mqtt.h"
#include "secrets.h"

// ======================= CONFIGURACIÓN =======================

// Usar el sensor por defecto
#ifndef SIMULATE
#define SIMULATE 0
#endif

// Pines I2C (OLED y MMA8452Q)
#ifndef I2C_SCL_PIN
// #define I2C_SCL_PIN 12
#define I2C_SCL_PIN 2
#endif
#ifndef I2C_SDA_PIN
// #define I2C_SDA_PIN 14
#define I2C_SDA_PIN 1
#endif

// Dirección I2C del MMA8452Q: 0x1D o 0x1C
#define MMA_ADDR 0x1D

// Botón de calibración (a GND, usa pull-up interno). Pon -1 para desactivar.
// En ESP32 / ESP8266 se usa GPIO0, que es el botón BOOT/FLASH de la placa.
#define CAL_BUTTON_PIN 0
#define CAL_HOLD_MS 2000
// Pulsación mínima para cambiar de página (antirrebote)
#define PAGE_PRESS_MIN_MS 50

// Orientación de montaje del sensor.
// Indica qué eje del chip (0 = X, 1 = Y, 2 = Z) apunta hacia delante,
// hacia la izquierda y hacia arriba del coche, y su signo (+1 / -1).
// Por defecto: X hacia delante, Y hacia la izquierda, Z hacia arriba.
#define AXIS_FWD 0
#define SIGN_FWD (+1)
#define AXIS_LEFT 1
#define SIGN_LEFT (+1)
#define AXIS_UP 2
#define SIGN_UP (+1)

// Si el dibujo se inclina al revés que la realidad, cambia a -1
#define ROLL_DRAW_SIGN (+1)
#define PITCH_DRAW_SIGN (+1)

// Amplificación visual: 1° real se dibuja como DISPLAY_GAIN grados,
// para que inclinaciones pequeñas se vean. El número muestra el valor real.
#define DISPLAY_GAIN 3.0f
#define MAX_DRAW_ANGLE 40.0f

// Girar también el dibujo del coche (1) o dejarlo fijo y mover sólo las líneas (0)
#define ROTATE_CAR 0

// Margen para considerar el eje nivelado (grados)
#define LEVEL_TOLERANCE 0.5f

// Fuente del número de grados (debe incluir el símbolo °, fuentes *_tf).
// Otras opciones probadas: u8g2_font_7x13B_tf (9 px), u8g2_font_6x12_tf (7 px),
// u8g2_font_5x7_tf (6 px). Los coches se colocan solos debajo del texto.
#define TEXT_FONT u8g2_font_helvB10_tf

// Fuentes de la página de temperaturas: etiqueta y valor (con °)
#define LABEL_FONT u8g2_font_5x7_tf
#define VALUE_FONT u8g2_font_helvB12_tf

// Filtro paso bajo (0..1): más bajo = más estable pero más lento
#define FILTER_ALPHA 0.08f

// ==============================================================

// u8g2.begin() inicializa Wire en estos pines; el MMA8452Q comparte el bus
U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C u8g2(U8G2_R0, /* reset=*/U8X8_PIN_NONE,
                                             /* clock=*/I2C_SCL_PIN, /* data=*/I2C_SDA_PIN);

// ---------------------- MMA8452Q ----------------------
enum : uint8_t {
  REG_OUT_X_MSB = 0x01,
  REG_WHO_AM_I = 0x0D,
  REG_XYZ_DATA_CFG = 0x0E,
  REG_CTRL_REG1 = 0x2A,
  REG_CTRL_REG2 = 0x2B,
};

static bool mmaWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MMA_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static uint8_t mmaRead(uint8_t reg) {
  Wire.beginTransmission(MMA_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom((uint8_t)MMA_ADDR, (uint8_t)1) != 1) return 0;
  return Wire.read();
}

static bool mmaInit() {
  if (mmaRead(REG_WHO_AM_I) != 0x2A) return false;
  mmaWrite(REG_CTRL_REG1, 0x00);     // standby para poder configurar
  mmaWrite(REG_XYZ_DATA_CFG, 0x00);  // rango ±2 g (máxima resolución)
  mmaWrite(REG_CTRL_REG2, 0x02);     // modo alta resolución
  mmaWrite(REG_CTRL_REG1, 0x25);     // ODR 50 Hz, bajo ruido, activo
  return true;
}

// Lee aceleración en g (±2 g, 12 bits, 1024 cuentas/g)
static bool mmaReadG(float g[3]) {
  Wire.beginTransmission(MMA_ADDR);
  Wire.write(REG_OUT_X_MSB);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MMA_ADDR, (uint8_t)6) != 6) return false;
  for (uint8_t i = 0; i < 3; i++) {
    uint8_t hi = Wire.read();
    uint8_t lo = Wire.read();
    int16_t v = (int16_t)((uint16_t)hi << 8 | lo);
    g[i] = (v / 16) / 1024.0f;  // 12 bits justificados a la izquierda
  }
  return true;
}

// ---------------------- Calibración (NVS) ----------------------
struct Calib {
  float rollOff;
  float pitchOff;
};
static Calib cal = {0.0f, 0.0f};
static Preferences prefs;

static void loadCalib() {
  prefs.begin("calib", true);  // solo lectura
  float r = prefs.getFloat("roll", 0.0f);
  float p = prefs.getFloat("pitch", 0.0f);
  prefs.end();
  if (!isnan(r) && !isnan(p) && fabs(r) < 45 && fabs(p) < 45) {
    cal = {r, p};
  }
}

static void saveCalib() {
  prefs.begin("calib", false);
  prefs.putFloat("roll", cal.rollOff);
  prefs.putFloat("pitch", cal.pitchOff);
  prefs.end();
}

// ---------------------- Dibujo ----------------------
struct Pt {
  int8_t x, y;  // coordenadas del dibujo, y hacia ARRIBA, origen en el centro
};

static inline int iround(float v) { return (int)(v + (v >= 0 ? 0.5f : -0.5f)); }

// Rota (x,y) un ángulo (cos c, sen s) antihorario y lo pasa a pantalla
static inline void toScreen(float x, float y, float c, float s, int cx, int cy, int &sx, int &sy) {
  sx = cx + iround(x * c - y * s);
  sy = cy - iround(x * s + y * c);
}

static void drawPoly(const Pt *p, uint8_t n, bool closed, float c, float s, int cx, int cy) {
  int x0, y0, x1, y1;
  toScreen(p[0].x, p[0].y, c, s, cx, cy, x0, y0);
  int fx = x0, fy = y0;
  for (uint8_t i = 1; i < n; i++) {
    toScreen(p[i].x, p[i].y, c, s, cx, cy, x1, y1);
    u8g2.drawLine(x0, y0, x1, y1);
    x0 = x1;
    y0 = y1;
  }
  if (closed) u8g2.drawLine(x0, y0, fx, fy);
}

static void drawCircleRot(int8_t x, int8_t y, uint8_t r, float c, float s, int cx, int cy) {
  int sx, sy;
  toScreen(x, y, c, s, cx, cy, sx, sy);
  u8g2.drawCircle(sx, sy, r);
}

#define N(a) (uint8_t)(sizeof(a) / sizeof(a[0]))

// Rectángulo relleno (x0..x1, y0..y1 en coordenadas del dibujo), rotado
static void fillRectRot(int8_t x0, int8_t y0, int8_t x1, int8_t y1, float c, float s, int cx,
                        int cy) {
  if (s == 0.0f && c == 1.0f) {  // sin giro: caja exacta
    u8g2.drawBox(cx + x0, cy - y1, x1 - x0 + 1, y1 - y0 + 1);
    return;
  }
  int ax, ay, bx, by, qx, qy, dx, dy;
  toScreen(x0 - 0.5f, y0 - 0.5f, c, s, cx, cy, ax, ay);
  toScreen(x1 + 0.5f, y0 - 0.5f, c, s, cx, cy, bx, by);
  toScreen(x1 + 0.5f, y1 + 0.5f, c, s, cx, cy, qx, qy);
  toScreen(x0 - 0.5f, y1 + 0.5f, c, s, cx, cy, dx, dy);
  u8g2.drawTriangle(ax, ay, bx, by, qx, qy);
  u8g2.drawTriangle(ax, ay, qx, qy, dx, dy);
}

// --- Autocaravana integral vista de frente ---
static const Pt FRONT_BODY[] = {{-13, -4}, {-12, 8}, {-10, 9}, {10, 9}, {12, 8}, {13, -4}};
static const Pt FRONT_SKYLIGHT[] = {{-4, 9}, {-3, 10}, {3, 10}, {4, 9}};      // claraboya
static const Pt FRONT_GLASS[] = {{-11, 1}, {-10, 6}, {10, 6}, {11, 1}};       // parabrisas
static const Pt FRONT_MIRROR_L[] = {{-12, 7}, {-15, 8}, {-15, 3}};            // retrovisores
static const Pt FRONT_MIRROR_R[] = {{12, 7}, {15, 8}, {15, 3}};               //  "de orejas"
static const Pt FRONT_STRIPE_L[] = {{-11, 7}, {-6, 8}};                       // franja techo
static const Pt FRONT_STRIPE_R[] = {{6, 8}, {11, 7}};
static const Pt FRONT_WIPER_L[] = {{-8, 2}, {-3, 4}};                         // limpiaparabrisas
static const Pt FRONT_WIPER_R[] = {{1, 2}, {6, 4}};
static const Pt FRONT_LIGHT_L[] = {{-12, -1}, {-8, -2}};                      // faros
static const Pt FRONT_LIGHT_R[] = {{12, -1}, {8, -2}};
static const Pt FRONT_GRILLE[] = {{-3, -2}, {3, -2}};
static const Pt FRONT_BUMPER[] = {{-14, -5}, {14, -5}};                       // parachoques

static void drawCarFront(float c, float s, int cx, int cy) {
  drawPoly(FRONT_BODY, N(FRONT_BODY), true, c, s, cx, cy);
  drawPoly(FRONT_SKYLIGHT, N(FRONT_SKYLIGHT), false, c, s, cx, cy);
  drawPoly(FRONT_GLASS, N(FRONT_GLASS), true, c, s, cx, cy);
  drawPoly(FRONT_MIRROR_L, N(FRONT_MIRROR_L), false, c, s, cx, cy);
  drawPoly(FRONT_MIRROR_R, N(FRONT_MIRROR_R), false, c, s, cx, cy);
  drawPoly(FRONT_STRIPE_L, N(FRONT_STRIPE_L), false, c, s, cx, cy);
  drawPoly(FRONT_STRIPE_R, N(FRONT_STRIPE_R), false, c, s, cx, cy);
  drawPoly(FRONT_WIPER_L, N(FRONT_WIPER_L), false, c, s, cx, cy);
  drawPoly(FRONT_WIPER_R, N(FRONT_WIPER_R), false, c, s, cx, cy);
  drawPoly(FRONT_LIGHT_L, N(FRONT_LIGHT_L), false, c, s, cx, cy);
  drawPoly(FRONT_LIGHT_R, N(FRONT_LIGHT_R), false, c, s, cx, cy);
  drawPoly(FRONT_GRILLE, N(FRONT_GRILLE), false, c, s, cx, cy);
  drawPoly(FRONT_BUMPER, N(FRONT_BUMPER), false, c, s, cx, cy);
  fillRectRot(-12, -8, -9, -6, c, s, cx, cy);  // ruedas
  fillRectRot(9, -8, 12, -6, c, s, cx, cy);
}

// --- Autocaravana integral vista de lado (cabina a la derecha) ---
static const Pt SIDE_BODY[] = {{-15, -3}, {-15, 8}, {-14, 9}, {10, 9}, {14, 2}, {14, -3}};
static const Pt SIDE_SKYLIGHT[] = {{-6, 9}, {-5, 10}, {-1, 10}, {0, 9}};    // claraboya
static const Pt SIDE_CAB_WIN[] = {{7, 3}, {7, 7}, {10, 7}, {12, 3}};        // ventanilla cabina
static const Pt SIDE_MIRROR[] = {{11, 8}, {15, 8}, {15, 5}};                // retrovisor de oreja
static const Pt SIDE_WIN[] = {{-13, 3}, {-13, 7}, {-7, 7}, {-7, 3}};        // ventana grande
static const Pt SIDE_DOOR[] = {{-5, -3}, {-5, 7}, {-2, 7}, {-2, -3}};       // puerta
static const Pt SIDE_WIN2[] = {{0, 4}, {0, 7}, {4, 7}, {4, 4}};             // ventana pequeña
static const Pt SIDE_BUMPER[] = {{14, -3}, {16, -3}, {16, -1}, {14, -1}};   // parachoques
static const Pt SIDE_STRIPE_REAR[] = {{-15, 0}, {-6, 1}};                   // franja que sube
static const Pt SIDE_STRIPE_FRONT[] = {{-1, 1}, {4, 2}, {13, 2}};
static const Pt SIDE_RACK[] = {{-16, -1}, {-16, 4}};                        // portabicicletas
static const Pt SIDE_BIKE[] = {{-17, 1}, {-16, 4}, {-17, 4}};               //  y cuadro de la bici

static void drawCarSide(float c, float s, int cx, int cy) {
  drawPoly(SIDE_BODY, N(SIDE_BODY), true, c, s, cx, cy);
  drawPoly(SIDE_SKYLIGHT, N(SIDE_SKYLIGHT), false, c, s, cx, cy);
  drawPoly(SIDE_CAB_WIN, N(SIDE_CAB_WIN), true, c, s, cx, cy);
  drawPoly(SIDE_MIRROR, N(SIDE_MIRROR), false, c, s, cx, cy);
  drawPoly(SIDE_WIN, N(SIDE_WIN), true, c, s, cx, cy);
  drawPoly(SIDE_DOOR, N(SIDE_DOOR), false, c, s, cx, cy);
  drawPoly(SIDE_WIN2, N(SIDE_WIN2), true, c, s, cx, cy);
  drawPoly(SIDE_BUMPER, N(SIDE_BUMPER), true, c, s, cx, cy);
  drawPoly(SIDE_STRIPE_REAR, N(SIDE_STRIPE_REAR), false, c, s, cx, cy);
  drawPoly(SIDE_STRIPE_FRONT, N(SIDE_STRIPE_FRONT), false, c, s, cx, cy);
  drawPoly(SIDE_RACK, N(SIDE_RACK), false, c, s, cx, cy);
  drawPoly(SIDE_BIKE, N(SIDE_BIKE), false, c, s, cx, cy);
  drawCircleRot(-17, 1, 2, c, s, cx, cy);  // rueda de la bici
  drawCircleRot(-9, -4, 3, c, s, cx, cy);  // rueda trasera
  drawCircleRot(9, -4, 3, c, s, cx, cy);   // rueda delantera
}

// Líneas a ambos lados del coche, inclinadas con el ángulo
// rIn: distancia del centro a la que empiezan las líneas (deja hueco al dibujo)
static void drawTiltLines(float c, float s, int cx, int cy, float rIn) {
  const float rOut = 31;
  int x0, y0, x1, y1;
  toScreen(-rOut, 0, c, s, cx, cy, x0, y0);
  toScreen(-rIn, 0, c, s, cx, cy, x1, y1);
  u8g2.drawLine(x0, y0, x1, y1);
  toScreen(rIn, 0, c, s, cx, cy, x0, y0);
  toScreen(rOut, 0, c, s, cx, cy, x1, y1);
  u8g2.drawLine(x0, y0, x1, y1);
}

// Texto del ángulo centrado arriba; en vídeo inverso si está nivelado
static void drawAngleText(float angle, int cx) {
  char buf[16];
  int t = iround(angle * 10.0f);  // décimas (sin printf de float, vale para AVR)
  char sign = t < 0 ? '-' : (t > 0 ? '+' : ' ');
  if (t < 0) t = -t;
  snprintf(buf, sizeof(buf), "%c%d.%d\xC2\xB0", sign, t / 10, t % 10);

  int w = u8g2.getUTF8Width(buf);
  int x = cx - w / 2;
  bool level = fabs(angle) < LEVEL_TOLERANCE;

  u8g2.setDrawColor(level ? 1 : 0);
  int h = u8g2.getAscent() + 1;  // alto de las cifras + 1 px de margen

  u8g2.drawBox(x - 2, 0, w + 4, h);
  u8g2.setDrawColor(level ? 0 : 1);
  u8g2.drawUTF8(x, h, buf);
  u8g2.setDrawColor(1);
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void drawView(float angle, float drawSign, int cx, bool front) {
  // Centro de los coches: justo debajo del texto (el coche ocupa 11 px por
  // encima del centro y 8 por debajo), sin salirse de la pantalla
  int cy = u8g2.getAscent() + 1 + 11;
  if (cy > 31 - 8) cy = 31 - 8;
  float a = clampf(angle * DISPLAY_GAIN, -MAX_DRAW_ANGLE, MAX_DRAW_ANGLE) * drawSign;
  float rad = a * (float)M_PI / 180.0f;
  float c = cosf(rad), s = sinf(rad);

  drawTiltLines(c, s, cx, cy, front ? 18 : 21);  // el lateral lleva portabicis detrás
#if ROTATE_CAR
  if (front) drawCarFront(c, s, cx, cy);
  else drawCarSide(c, s, cx, cy);
#else
  if (front) drawCarFront(1, 0, cx, cy);
  else drawCarSide(1, 0, cx, cy);
#endif
  drawAngleText(angle, cx);  // al final, para que quede por encima
}

static void showMessage(const char *l1, const char *l2) {
  u8g2.clearBuffer();
  u8g2.drawStr(0, 12, l1);
  u8g2.drawStr(0, 26, l2);
  u8g2.sendBuffer();
}

static void drawInclinationPage(float roll, float pitch) {
  drawView(roll, ROLL_DRAW_SIGN, 32, true);     // izquierda: de frente
  drawView(pitch, PITCH_DRAW_SIGN, 96, false);  // derecha: de lado
}

// Etiqueta pequeña arriba y valor grande debajo, centrados en cx
static void drawTempValue(const char *label, const mqtt::Dato &d, int cx) {
  char buf[16];
  if (d.valido()) {
    int t = iround(d.valor * 10.0f);
    const char *sign = t < 0 ? "-" : "";
    if (t < 0) t = -t;
    snprintf(buf, sizeof(buf), "%s%d.%d\xC2\xB0" "C", sign, t / 10, t % 10);
  } else {
    snprintf(buf, sizeof(buf), "--.-\xC2\xB0" "C");
  }

  u8g2.setFont(LABEL_FONT);
  u8g2.drawUTF8(cx - u8g2.getUTF8Width(label) / 2, u8g2.getAscent() + 1, label);
  u8g2.setFont(VALUE_FONT);
  u8g2.drawUTF8(cx - u8g2.getUTF8Width(buf) / 2, 31 - 2, buf);
  u8g2.setFont(TEXT_FONT);
}

static void drawTempPage() {
  drawTempValue("INTERIOR", mqtt::tempInterior, 32);
  drawTempValue("EXTERIOR", mqtt::tempExterior, 96);
  u8g2.drawVLine(64, 2, 28);
  // Sin conexión MQTT: marca en la esquina superior derecha
  if (!mqtt::connected()) {
    u8g2.drawLine(124, 0, 127, 3);
    u8g2.drawLine(124, 3, 127, 0);
  }
}

enum Page : uint8_t { PAGE_INCLINATION, PAGE_TEMP, PAGE_COUNT };
static uint8_t page = PAGE_INCLINATION;

static void nextPage() { page = (page + 1) % PAGE_COUNT; }

static void drawScreen(float roll, float pitch) {
  // Buffer completo (_F_): se dibuja en RAM y se envía de una vez
  u8g2.clearBuffer();
  switch (page) {
    case PAGE_TEMP: drawTempPage(); break;
    default: drawInclinationPage(roll, pitch); break;
  }
  u8g2.sendBuffer();
}

// ---------------------- WiFi ----------------------
// No bloquea: la conexión se hace en segundo plano y la pantalla sigue
// actualizándose. Si se pierde, se reintenta cada WIFI_RETRY_MS.
static void wifiBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[WiFi] Conectando a '%s'\n", WIFI_SSID);
}

static void wifiLoop(uint32_t now) {
  static bool wasConnected = false;
  static uint32_t lastTry = 0;
  bool conn = WiFi.status() == WL_CONNECTED;
  if (conn != wasConnected) {
    wasConnected = conn;
    if (conn) Serial.printf("[WiFi] Conectado. IP: %s\n", WiFi.localIP().toString().c_str());
    else Serial.println("[WiFi] Desconectado");
    lastTry = now;
  }
  if (!conn && now - lastTry >= WIFI_RETRY_MS) {
    lastTry = now;
    Serial.println("[WiFi] Reintentando...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

#if SIMULATE
// ---------------------- Simulación ----------------------
static bool simAuto = true;
static float simRoll = 0, simPitch = 0;

static void simPrintState() {
  Serial.print(F("SIM lateral="));
  Serial.print(simRoll, 1);
  Serial.print(F("  longitudinal="));
  Serial.print(simPitch, 1);
  Serial.println(simAuto ? F("  (auto)") : F("  (manual)"));
}

// Lee órdenes por el puerto serie sin bloquear
static void simHandleSerial() {
  static char line[32];
  static uint8_t len = 0;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch != '\n' && ch != '\r') {
      if (len < sizeof(line) - 1) line[len++] = ch;
      continue;
    }
    if (len == 0) continue;
    line[len] = '\0';
    len = 0;

    char *p = line;
    while (*p == ' ') p++;
    if (strncmp(p, "auto", 4) == 0) {
      simAuto = true;
    } else if (*p == 'n' || *p == 'N') {
      nextPage();
      continue;
    } else if (*p == 'r' || *p == 'R') {
      simRoll = (float)atof(p + 1);
      simAuto = false;
    } else if (*p == 'p' || *p == 'P') {
      simPitch = (float)atof(p + 1);
      simAuto = false;
    } else {
      char *end;
      float a = (float)strtod(p, &end);
      if (end == p) {
        Serial.println(F("Ordenes: \"-2.5 1.3\", \"r -2.5\", \"p 1.3\", \"auto\", \"n\""));
        continue;
      }
      simRoll = a;
      char *end2;
      float b = (float)strtod(end, &end2);
      if (end2 != end) simPitch = b;
      simAuto = false;
    }
    simPrintState();
  }
}

static void simUpdate(uint32_t now) {
  simHandleSerial();
  if (simAuto) {
    // Oscilaciones lentas con periodos distintos; pasan por 0 de vez en cuando
    float t = now / 1000.0f;
    simRoll = 6.0f * sinf(t * 0.45f);
    simPitch = 4.0f * sinf(t * 0.29f + 1.0f);
  }
}
#endif

// ---------------------- Programa ----------------------
#if !SIMULATE
static float fg[3] = {0, 0, 1};  // aceleración filtrada (delante, izquierda, arriba)
static bool firstSample = true;
#endif

void setup() {
  Serial.begin(115200);
#if CAL_BUTTON_PIN >= 0
  pinMode(CAL_BUTTON_PIN, INPUT_PULLUP);
#endif

  u8g2.setBusClock(400000);
  u8g2.begin();  // inicializa también Wire en los pines indicados
  u8g2.setFont(TEXT_FONT);

#if SIMULATE
  showMessage("SIMULACION", "sin sensor");
  Serial.println(F("Modo simulacion. Ordenes: \"-2.5 1.3\", \"r -2.5\", \"p 1.3\", \"auto\", \"n\""));
  delay(1000);
#else
  loadCalib();
  while (!mmaInit()) {
    showMessage("MMA8452Q no", "encontrado");
    Serial.println(F("MMA8452Q no encontrado (revisa MMA_ADDR y cableado)"));
    delay(1000);
  }
#endif

  wifiBegin();
  mqtt::begin();
}

void loop() {
  static uint32_t lastDraw = 0;
  uint32_t now = millis();
  float roll, pitch;

#if SIMULATE
  simUpdate(now);
  roll = simRoll;
  pitch = simPitch;
#else
  static uint32_t lastSample = 0;

  // ---- Lectura y filtrado a 50 Hz ----
  if (now - lastSample >= 20) {
    lastSample = now;
    float raw[3];
    if (mmaReadG(raw)) {
      float v[3] = {SIGN_FWD * raw[AXIS_FWD], SIGN_LEFT * raw[AXIS_LEFT], SIGN_UP * raw[AXIS_UP]};
      for (uint8_t i = 0; i < 3; i++) {
        fg[i] = firstSample ? v[i] : fg[i] + FILTER_ALPHA * (v[i] - fg[i]);
      }
      firstSample = false;
    }
  }

  // Ángulos en grados
  //  roll  > 0: lado izquierdo más alto (derecho más bajo)
  //  pitch > 0: morro más alto
  float rollRaw = atan2f(fg[1], fg[2]) * 180.0f / (float)M_PI;
  float pitchRaw = atan2f(fg[0], sqrtf(fg[1] * fg[1] + fg[2] * fg[2])) * 180.0f / (float)M_PI;
  roll = rollRaw - cal.rollOff;
  pitch = pitchRaw - cal.pitchOff;
#endif

  // ---- Botón: pulsación corta = página siguiente, larga = calibrar ----
#if CAL_BUTTON_PIN >= 0
  static uint32_t pressStart = 0;
  if (digitalRead(CAL_BUTTON_PIN) == LOW) {
    if (pressStart == 0) pressStart = now ? now : 1;
    if (pressStart != 0xFFFFFFFF && now - pressStart >= CAL_HOLD_MS) {
#if !SIMULATE
      cal.rollOff = rollRaw;
      cal.pitchOff = pitchRaw;
      saveCalib();
      showMessage("Calibrado", "nivel = 0.0");
      delay(1200);
#endif
      pressStart = 0xFFFFFFFF;  // no repetir hasta soltar
    }
  } else {
    if (pressStart != 0 && pressStart != 0xFFFFFFFF && now - pressStart >= PAGE_PRESS_MIN_MS) {
      nextPage();
    }
    pressStart = 0;
  }
#endif

  // ---- Red ----
  wifiLoop(now);
  mqtt::loop(/* tiltX = */ pitch, /* tiltY = */ roll);

  // ---- Pantalla a ~20 fps ----
  if (now - lastDraw >= 50) {
    lastDraw = now;
    drawScreen(roll, pitch);
  }
}
