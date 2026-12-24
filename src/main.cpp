// ===== Control con el boton BOOT =====
// En la cara: 1 clic cambia la expresion (sonriente -> enfadado -> triste ->
//   angustiado -> mareado -> pensando -> durmiendo -> con sueno -> sonriente)
// 2 clics: mira a los lados
// Pulsacion larga: cara -> pecera -> Lumi -> Tirador -> cara
// En Lumi cada pulsacion la hace volar; en Tirador abre y cierra el grifo.
// En los dos la pulsacion larga sale del juego
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Cara.h>
#include <Pecera.h>
#include <Lumi.h>
#include <Tirador.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32
#define BOTON     0  // boton BOOT de la placa

const int ANCHO_PANTALLA = 320;
const int ALTO_PANTALLA = 170;

// Tiempos, en milisegundos
const int ESPERA_CLICS = 400;     // margen para seguir haciendo clic
const int PULSACION_LARGA = 800;  // desde aqui cuenta como larga

// ----- Colores -----

constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Cada nombre es la posicion de su color en la paleta (mismo orden)
enum Color { NEGRO, BLANCO, CARA, NARANJA, AZUL,
             AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA,
             SOL, TRONCO, NOCHE, LUNA, BAMBU, BAMBU_CLARO, BAMBU_NUDO, BRILLO, ALA,
             VERDE, TOTAL_COLORES };  // Tirador pone sus colores a partir de aqui

uint16_t paleta[TOTAL_COLORES + Tirador::NUM_COLORES] = {
  rgb(0, 0, 0), rgb(255, 255, 255), rgb(0, 255, 255),
  rgb(255, 130, 0), rgb(60, 170, 255),
  rgb(10, 55, 115), rgb(40, 110, 180), rgb(225, 195, 130), rgb(30, 140, 70),
  rgb(170, 220, 255),
  rgb(255, 225, 60), rgb(120, 75, 40), rgb(18, 20, 56), rgb(240, 235, 205),
  rgb(80, 150, 85), rgb(140, 200, 120), rgb(40, 90, 55), rgb(110, 95, 40),
  rgb(190, 200, 240),
  rgb(120, 220, 60)
};

// ----- Estado -----

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas8 lienzo(ANCHO_PANTALLA, ALTO_PANTALLA);  // imagen completa en memoria

void dibujarEscena();

Cara cara(lienzo, { NEGRO, CARA, AZUL, VERDE }, dibujarEscena);
Pecera pecera(lienzo, {
  AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA,
  BLANCO, NEGRO,
  NARANJA, AZUL
});
Lumi juego(lienzo, {
  NEGRO, BLANCO,
  NOCHE, LUNA, ALA,
  BAMBU, BAMBU_CLARO, BAMBU_NUDO,
  BRILLO, SOL, TRONCO, NARANJA, ALA
});
Tirador tirador(lienzo, TOTAL_COLORES);

// En el orden en que cambian con la pulsacion larga
enum Modo { MODO_CARA, MODO_PECERA, MODO_JUEGO, MODO_TIRADOR };
int modo = MODO_CARA;

volatile int clics = 0;
volatile unsigned long ultimoCambio = 0;

// Se ejecuta sola cada vez que el boton se pulsa o se suelta
void IRAM_ATTR alCambiar() {
  unsigned long ahora = millis();
  if (ahora - ultimoCambio > 30 && digitalRead(BOTON) == LOW) {
    clics = clics + 1;
  }
  ultimoCambio = ahora;
}

// ----- Pantalla -----

// Envia el lienzo entero a la pantalla, traduciendo la paleta a colores
void enviarLienzo() {
  static uint16_t fila[ANCHO_PANTALLA];
  uint8_t* pixeles = lienzo.getBuffer();

  tft.startWrite();
  tft.setAddrWindow(0, 0, ANCHO_PANTALLA, ALTO_PANTALLA);
  for (int y = 0; y < ALTO_PANTALLA; y++) {
    for (int x = 0; x < ANCHO_PANTALLA; x++) {
      fila[x] = paleta[*pixeles++];
    }
    tft.writePixels(fila, ANCHO_PANTALLA);
  }
  tft.endWrite();
}

// Muestra un fotograma de lo que toque
// Durante un gesto se ve la cara aunque se este en otra pantalla
void dibujarEscena() {
  if (cara.haciendoGesto() || modo == MODO_CARA) cara.dibujar();
  else if (modo == MODO_PECERA) pecera.dibujar();
  else if (modo == MODO_JUEGO) juego.dibujar();
  else tirador.dibujar();
  enviarLienzo();
  delay(1);
}

void esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    dibujarEscena();
  }
}

// ----- Programa principal -----

// Pulsacion larga: pasa a la siguiente pantalla
void siguienteModo() {
  modo = modo < MODO_TIRADOR ? modo + 1 : MODO_CARA;
  if (modo == MODO_JUEGO) juego.reiniciar();
  if (modo == MODO_TIRADOR) tirador.reiniciar();
  while (digitalRead(BOTON) == LOW) {  // espera a que sueltes el boton
    dibujarEscena();
  }
  esperar(50);  // ignora los rebotes al soltarlo
}

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  pinMode(BOTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BOTON), alCambiar, CHANGE);

  tft.init(170, 320);
  tft.setRotation(1);
  lienzo.setTextWrap(false);
  cara.dibujar();
  enviarLienzo();

  // Los colores de Tirador van detras de los de la paleta
  for (int i = 0; i < Tirador::NUM_COLORES; i++) paleta[TOTAL_COLORES + i] = Tirador::PALETA[i];

  juego.begin();    // leen los records guardados
  tirador.begin();
}

void loop() {
  static unsigned long ultimoParpadeo = 0;
  static unsigned long espera = 2000;

  unsigned long cambio = ultimoCambio;
  unsigned long tiempo = millis() - cambio;  // desde que se pulso o se solto
  bool pulsado = digitalRead(BOTON) == LOW;

  // En los juegos cada pulsacion cuenta al momento, sin esperar a ver si hay mas
  static int clicsVolados = 0;
  if (modo == MODO_JUEGO || modo == MODO_TIRADOR) {
    while (clicsVolados < clics) {
      if (modo == MODO_JUEGO) juego.volar();
      else tirador.pulsar();
      clicsVolados++;
    }
    if (!pulsado && tiempo > 50) clics = 0;
  }
  if (clics == 0) clicsVolados = 0;

  if (clics > 0 && pulsado && tiempo >= PULSACION_LARGA) {
    siguienteModo();
    clics = 0;
    ultimoParpadeo = millis();
  } else if (clics > 0 && !pulsado && tiempo > ESPERA_CLICS) {
    int total = clics;

    if (total == 1 && modo == MODO_CARA) cara.siguienteExpresion();
    else if (total == 2) cara.mirarALosLados();

    clics = 0;  // olvida los clics hechos durante el gesto
    ultimoParpadeo = millis();
  }

  // Solo parpadea si se ve la cara y no se estan contando clics
  if (modo == MODO_CARA && clics == 0 && millis() - ultimoParpadeo >= espera) {
    cara.parpadear();
    ultimoParpadeo = millis();
    espera = random(1500, 4000);
  }

  dibujarEscena();
}
