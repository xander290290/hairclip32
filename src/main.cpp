/* ===== igpresentacion =====
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32

const char* TEXTO = "@xndr_.47";
const int ANCHO_PANTALLA = 320;
const int ALTO_TEXTO = 48;
const int VELOCIDAD = 2;

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 lienzo(ANCHO_PANTALLA, ALTO_TEXTO);

int x = ANCHO_PANTALLA;
int anchoTexto;

void setup() {
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  tft.init(170, 320);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);

  lienzo.setTextWrap(false);
  lienzo.setTextColor(ST77XX_GREEN);
  lienzo.setTextSize(6);
  anchoTexto = strlen(TEXTO) * 6 * 6;
}

void loop() {
  lienzo.fillScreen(ST77XX_BLACK);
  lienzo.setCursor(x, 0);
  lienzo.print(TEXTO);
  tft.drawRGBBitmap(0, 61, lienzo.getBuffer(), ANCHO_PANTALLA, ALTO_TEXTO);

  x = x - VELOCIDAD;
  if (x < -anchoTexto) {
    x = ANCHO_PANTALLA;
  }
  delay(10);
}
===== fin de igpresentacion ===== */

// ===== Control con el boton BOOT o desde el movil (http://192.168.4.1) =====
// 1 clic: guino | 2 clics: mira a los lados | 3 clics: pasa @xndr_.47
// Pulsacion larga: cara -> pecera -> @miss_emma.06 en bucle
//                  -> perro en el parque -> imagen guardada -> minijuego -> cara
// En el minijuego cada pulsacion hace volar a Lumi; la larga sale del juego
// Solo desde el movil: ojos de corazon, textos y subir imagenes
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32
#define BOTON     0  // boton BOOT de la placa

// Red WiFi que crea la placa
const char* WIFI_NOMBRE = "ESP32X";
const char* WIFI_CLAVE = "10221022";  // minimo 8 caracteres

const int ANCHO_PANTALLA = 320;
const int ALTO_PANTALLA = 170;

// Textos del boton
const char* IG_CLICS = "@xndr_.47";      // 3 clics, una vez
const char* IG_LARGA = "@miss_emma.06";  // pulsacion larga, en bucle
const int IG_TAMANO = 6;
const int VELOCIDAD_TEXTO = 110;  // pixeles por segundo

// Medidas de la cara, en pixeles
const int OJO_ANCHO = 44;
const int OJO_ALTO = 64;
const int OJO_IZQ_X = 100;  // centro del ojo izquierdo
const int OJO_DER_X = 220;  // centro del ojo derecho
const int OJO_Y = 58;       // centro vertical de los dos ojos
const int MIRADA = 30;      // cuanto se mueven los ojos al mirar a un lado

// Tiempos, en milisegundos
const int ESPERA_CLICS = 400;     // margen para seguir haciendo clic
const int PULSACION_LARGA = 800;  // desde aqui cuenta como larga
const int DURACION_GUINO = 500;
const int DURACION_MIRADA = 400;  // cuanto se queda mirando a cada lado

// Minijuego: Lumi, una luciernaga que vuela entre canas de bambu
const int LUMI_X = 70;
const int SUELO_Y = 158;
const int BAMBU_ANCHO = 22;
const int BAMBU_SEPARACION = 130;
const int HUECO_INICIAL = 70;   // se estrecha 1 pixel por punto...
const int HUECO_MINIMO = 56;    // ...hasta llegar aqui
const int GRAVEDAD = 520;       // cuanto tira hacia abajo
const int IMPULSO = 170;        // cuanto sube con cada pulsacion
const int VELOCIDAD_INICIAL = 90;  // pixeles por segundo; sube 2 por punto
const int VELOCIDAD_MAXIMA = 140;

// ----- Colores -----

constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const uint16_t AZUL_TEXTO = rgb(30, 120, 255);

// Cada nombre es la posicion de su color en la paleta (mismo orden)
enum Color { NEGRO, BLANCO, CARA, TEXTO, NARANJA, AZUL,
             AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA,
             CORAZON, CONTORNO, SOMBRA, ROJO, ROSA,
             CIELO, SOL, COLINA, HIERBA, HOJAS, TRONCO, CAMINO,
             NOCHE, LUNA, BAMBU, BAMBU_CLARO, BAMBU_NUDO, BRILLO, ALA };

uint16_t paleta[] = {
  rgb(0, 0, 0), rgb(255, 255, 255), rgb(0, 255, 255), rgb(30, 120, 255),
  rgb(255, 130, 0), rgb(60, 170, 255),
  rgb(10, 55, 115), rgb(40, 110, 180), rgb(225, 195, 130), rgb(30, 140, 70),
  rgb(170, 220, 255),
  rgb(30, 120, 255), rgb(55, 55, 70), rgb(205, 212, 225), rgb(225, 45, 45),
  rgb(255, 140, 165),
  rgb(135, 206, 235), rgb(255, 225, 60), rgb(125, 195, 100), rgb(75, 160, 70),
  rgb(35, 115, 50), rgb(120, 75, 40), rgb(220, 195, 145),
  rgb(18, 20, 56), rgb(240, 235, 205), rgb(80, 150, 85), rgb(140, 200, 120),
  rgb(40, 90, 55), rgb(110, 95, 40), rgb(190, 200, 240)
};

// ----- Perro en pixel art: cada letra es un cuadrado de color -----

const int PIXEL = 5;  // tamano de cada cuadrado
const int PERRO_COLUMNAS = 26;
const int PERRO_FILAS = 18;

const char* const PERRO_CUERPO[15] = {
  "................KKKKK.....",
  "...............KWWWWWK....",
  "..............KKWWWWWWK...",
  ".............KSSKWWWNWK...",
  ".KK..........KSSKWWWNWKKK.",
  "KWWK.........KSSKWWWWWWWNK",
  "KWWK.........KSSKWWWWWWWWK",
  ".KWWK........KSSKWWWWKKKK.",
  ".KWWKKKKKKKKKKKKWWWWKP....",
  "..KWWWWWWWWWWWWRRRRRK.....",
  "..KWWWWWWWWWWWWWWWWWK.....",
  "..KWWWWWWWWWWWWWWWWWK.....",
  "..KWWWWWWWWWWWWWWWWSK.....",
  "..KWWWSSSSSSSSSWWWSK......",
  "..KWWKKKKKKKKKKWWSK......."
};

const char* const PERRO_PATAS[2][3] = {
  { ".KWWK.KWK...KWWKKWK.......",
    ".KWWK..KWK..KWWK.KWK......",
    ".KKKK..KKK..KKKK.KKK......" },
  { "...KWWKWK....KWWKWK.......",
    "...KWWKWK....KWWKWK.......",
    "...KKKKKK....KKKKKK......." }
};

// ----- Pagina de control -----

const char PAGINA[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32X</title>
<link rel="icon" href="data:,">
<style>
  * { box-sizing: border-box; }
  [hidden] { display: none !important; }
  body { margin: 0 auto; padding: 16px 16px 64px; max-width: 440px; background: radial-gradient(1100px 620px at 50% -12%, #17213b, #0b0f16) fixed; color: #fff; font-family: sans-serif; min-height: 100vh; }
  h1 { color: #0ff; text-align: center; margin: 8px 0; }
  h2 { font-size: 17px; margin: 28px 0 10px; }
  pre { white-space: pre-wrap; word-break: break-word; background: #1d2630; padding: 10px; border-radius: 10px; font-size: 14px; }
  #login { min-height: 88vh; display: flex; align-items: center; justify-content: center; }
  .card { width: 100%; max-width: 360px; background: #171f2b; border: 1px solid #263244; border-radius: 18px; padding: 30px 24px; box-shadow: 0 20px 55px rgba(0,0,0,.5); animation: aparece .35s ease; }
  .card h2 { text-align: center; margin: 4px 0 2px; }
  .card .sub { text-align: center; color: #93a4ba; margin: 0 0 20px; font-size: 14px; }
  .logo { width: 66px; height: 66px; margin: 0 auto 12px; border-radius: 50%; background: linear-gradient(135deg, #0ff, #0a8f82); color: #012; font-size: 34px; font-weight: bold; display: flex; align-items: center; justify-content: center; box-shadow: 0 8px 20px rgba(0,255,255,.25); }
  #loginError { color: #ff8a8a; text-align: center; min-height: 18px; margin: 12px 0 0; font-size: 14px; }
  @keyframes aparece { from { opacity: 0; transform: translateY(12px); } to { opacity: 1; transform: none; } }
  .botones { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
  button, input, select { width: 100%; min-height: 48px; padding: 10px; border: 0; border-radius: 10px; font-size: 16px; }
  button { background: #0cc; color: #012; font-weight: bold; }
  .borrar { background: #ff8a8a; }
  button { touch-action: manipulation; }
  label { display: block; margin: 12px 0; font-size: 15px; }
  label input, label select { margin-top: 6px; }
  input[type=range] { padding: 0; }
  input[type=color] { padding: 4px; background: #fff; }
  input[type=file] { background: #1d2630; color: #fff; }
  canvas { display: block; width: 100%; margin: 12px 0; border-radius: 10px; background: #000; }
  #estado { position: fixed; left: 0; right: 0; bottom: 0; margin: 0; padding: 14px; text-align: center; background: #1d2630; }
</style>
</head>
<body>
  <div id="login">
    <div class="card">
      <div class="logo">X</div>
      <h2>ESP32X</h2>
      <p class="sub">Inicia sesión para continuar</p>
      <label>Usuario <input id="loginUser" autocomplete="off" onkeydown="if(event.key==='Enter')entrar()"></label>
      <label>Contraseña <input id="loginPass" type="password" autocomplete="off" onkeydown="if(event.key==='Enter')entrar()"></label>
      <button onclick="entrar()">Entrar</button>
      <p id="loginError"></p>
    </div>
  </div>

  <div id="config" hidden>
  <h1>ESP32X</h1>
  <h2>Gestos</h2>
  <div class="botones">
    <button onclick="accion('guino')">Guiño</button>
    <button onclick="accion('mirar')">Mirar a los lados</button>
    <button onclick="accion('ig')">@xndr_.47 una vez</button>
  </div>

  <h2>Pantallas</h2>
  <div class="botones">
    <button onclick="accion('cara')">Cara</button>
    <button onclick="accion('corazones')">Ojos de corazón</button>
    <button onclick="accion('pecera')">Pecera</button>
    <button onclick="accion('igloop')">@miss_emma.06</button>
    <button onclick="accion('perro')">Perro en el parque</button>
    <button onclick="accion('imagen')">Imagen guardada</button>
  </div>

  <h2>Minijuego: Lumi</h2>
  <div class="botones">
    <button onclick="accion('juego')">Abrir el juego</button>
    <button onclick="accion('volar')">Volar</button>
  </div>

  <h2>Texto</h2>
  <input id="texto" maxlength="50" placeholder="Escribe algo..." aria-label="Texto">
  <label>Color <input id="color" type="color" value="#1e78ff"></label>
  <label>Tamaño: <span id="verTamano">6</span>
    <input id="tamano" type="range" min="1" max="20" value="6"></label>
  <label>Movimiento
    <select id="mueve">
      <option value="1">De derecha a izquierda</option>
      <option value="0">Fijo en el centro</option>
    </select></label>
  <label>Duración
    <select id="duracion">
      <option value="vez">Una pasada</option>
      <option value="segundos">Unos segundos</option>
      <option value="bucle">En bucle</option>
    </select></label>
  <label id="cajaSegundos">Segundos
    <input id="segundos" type="number" min="1" max="3600" value="10"></label>
  <button onclick="enviarTexto()">Mostrar texto</button>

  <h2>Imagen</h2>
  <input id="archivo" type="file" accept="image/*" aria-label="Elegir imagen">
  <label>Ajuste
    <select id="ajuste">
      <option value="entera">Ver la imagen entera</option>
      <option value="llenar">Llenar la pantalla (recorta)</option>
    </select></label>
  <canvas id="vista" width="320" height="170"></canvas>
  <div class="botones">
    <button onclick="enviarImagen()">Subir y mostrar</button>
    <button class="borrar" onclick="borrarImagen()">Quitar la guardada</button>
  </div>

  <h2>Cuenta</h2>
  <button onclick="verAccesos()">Ver accesos guardados</button>
  <pre id="accesos" hidden></pre>
  </div>

  <p id="estado">Listo</p>
<script>
  function el(id) { return document.getElementById(id); }
  function decir(t) { el('estado').textContent = t; }
  function pedir(url, opciones) {
    decir('Enviando...');
    return fetch(url, opciones)
      .then(function (r) { return r.text(); })
      .then(decir)
      .catch(function () { decir('Sin conexión con la placa'); });
  }
  function accion(tipo) { return pedir('/accion?tipo=' + tipo); }

  // ----- Texto -----
  function revisarOpciones() {
    var fijo = el('mueve').value === '0';
    el('duracion').options[0].disabled = fijo;  // un texto fijo no da pasadas
    if (fijo && el('duracion').value === 'vez') el('duracion').value = 'segundos';
    el('cajaSegundos').hidden = el('duracion').value !== 'segundos';
    el('verTamano').textContent = el('tamano').value;
  }
  ['mueve', 'duracion', 'tamano'].forEach(function (id) { el(id).oninput = revisarOpciones; });

  function enviarTexto() {
    // La pantalla no tiene tildes ni eñes: las cambia por la letra simple
    var t = el('texto').value.normalize('NFD').replace(/[^ -~]/g, '').trim();
    if (!t) { decir('Escribe un texto'); return; }
    return pedir('/texto?' + new URLSearchParams({
      texto: t, color: el('color').value.slice(1), tamano: el('tamano').value,
      mueve: el('mueve').value, duracion: el('duracion').value, segundos: el('segundos').value
    }));
  }

  // ----- Imagen -----
  var imagen = null;
  function pintarVista() {
    var c = el('vista').getContext('2d');
    c.fillStyle = '#000';
    c.fillRect(0, 0, 320, 170);
    if (!imagen) return;
    var ex = 320 / imagen.width, ey = 170 / imagen.height;
    var e = el('ajuste').value === 'llenar' ? Math.max(ex, ey) : Math.min(ex, ey);
    var w = imagen.width * e, h = imagen.height * e;
    c.drawImage(imagen, (320 - w) / 2, (170 - h) / 2, w, h);
  }
  el('ajuste').onchange = pintarVista;
  el('archivo').onchange = function () {
    var f = el('archivo').files[0];
    if (!f) return;
    var nueva = new Image();
    nueva.onload = function () {
      imagen = nueva;
      pintarVista();
      decir('Imagen lista para subir');
    };
    nueva.onerror = function () { decir('No se puede abrir esa imagen'); };
    nueva.src = URL.createObjectURL(f);
  };
  function enviarImagen() {
    if (!imagen) { decir('Elige antes una imagen'); return; }
    var p = el('vista').getContext('2d').getImageData(0, 0, 320, 170).data;
    var datos = new Uint16Array(320 * 170);  // 2 bytes por pixel, como la pantalla
    for (var i = 0; i < datos.length; i++) {
      datos[i] = ((p[i * 4] & 0xF8) << 8) | ((p[i * 4 + 1] & 0xFC) << 3) | (p[i * 4 + 2] >> 3);
    }
    var envio = new FormData();
    envio.append('imagen', new Blob([datos]), 'imagen.bin');
    return pedir('/imagen', { method: 'POST', body: envio });
  }
  function borrarImagen() {
    if (confirm('¿Quitar la imagen guardada en la placa?')) return accion('borrar');
  }
  function entrar() {
    el('loginError').textContent = '';
    return fetch('/login?' + new URLSearchParams({
      user: el('loginUser').value, pass: el('loginPass').value
    })).then(function (r) {
      if (!r.ok) throw 0;
      el('login').hidden = true;
      el('config').hidden = false;
      el('loginPass').value = '';
      decir('Listo');
    }).catch(function () {
      el('loginError').textContent = 'Usuario o contraseña incorrectos';
    });
  }
  function verAccesos() {
    var clave = prompt('Contraseña para ver los accesos:');
    if (clave === null) return;
    return fetch('/accesos?clave=' + encodeURIComponent(clave))
      .then(function (r) { if (!r.ok) throw 0; return r.text(); })
      .then(function (t) { var a = el('accesos'); a.hidden = false; a.textContent = t; })
      .catch(function () { decir('Clave incorrecta'); });
  }
  revisarOpciones();
</script>
</body>
</html>
)rawliteral";

// ----- Estado -----

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas8 lienzo(ANCHO_PANTALLA, ALTO_PANTALLA);  // imagen completa en memoria

// En el orden en que cambian con la pulsacion larga (los dos ultimos solo salen desde el movil)
enum Modo { MODO_CARA, MODO_PECERA, MODO_IG, MODO_PERRO, MODO_IMAGEN, MODO_JUEGO,
            MODO_CORAZONES, MODO_TEXTO };
int modo = MODO_CARA;

int altoIzq = OJO_ALTO;  // altura actual de cada ojo
int altoDer = OJO_ALTO;
int mirada = 0;          // desplazamiento de la cara: negativo = izquierda
bool haciendoGesto = false;
int radioCorazon = 16;   // cambia para que los corazones latan

enum Duracion { UNA_VEZ, SEGUNDOS, BUCLE };
struct Texto {
  String contenido;
  uint16_t color;
  int tamano;
  bool mueve;
  int duracion;
  int segundos;
};
Texto textoActual;           // el que se esta viendo
Texto textoWeb;              // el ultimo que ha llegado del movil
Texto textoBucle;            // el del movil que se ha dejado en bucle
bool textoTemporal = false;  // true: al acabar vuelve a la pantalla de antes
unsigned long textoInicio = 0;

struct Pez {
  float x, y;                // donde esta
  float destinoX, destinoY;  // hacia donde nada
  float velocidad;
  int lado;  // 1 mira a la derecha, -1 a la izquierda
  int color;
};
Pez peces[2] = {
  { 90, 60, 200, 100, 2.0, 1, NARANJA },
  { 230, 110, 80, 50, 1.5, -1, AZUL }
};
int burbujaY = 140;

int perroX = 0;
int perroLado = 1;

enum EstadoJuego { JUEGO_ESPERA, JUEGO_VOLANDO, JUEGO_FIN };
int estadoJuego = JUEGO_ESPERA;
struct Bambu {
  float x;
  int centro;   // altura del centro del hueco
  int hueco;    // tamano del hueco
  bool pasado;  // ya ha dado su punto
};
Bambu bambus[3];
float lumiY = 75;
float lumiVelocidad = 0;  // positiva = cae
int puntos = 0;
int record = 0;
unsigned long juegoTiempo = 0;  // ultimo fotograma
unsigned long juegoFin = 0;
Preferences memoria;  // guarda el record aunque se apague la placa

// Que hay ahora en la pantalla, para no redibujar de mas
enum Contenido { OTRA_COSA, BANDA_TEXTO, FOTO };
int enPantalla = OTRA_COSA;

const char* ARCHIVO_IMAGEN = "/imagen.bin";
const char* ARCHIVO_NUEVO = "/nueva.bin";
const size_t BYTES_IMAGEN = ANCHO_PANTALLA * ALTO_PANTALLA * 2;
File subida;
size_t subidaBytes = 0;
bool subidaBien = false;

String accionWeb = "";  // lo ultimo que se ha pedido desde el movil

// El servidor normal espera hasta 5 s a cada conexion vacia que abre el movil,
// y mientras tanto no atiende a las demas. Este las descarta enseguida.
class ServidorRapido : public WebServer {
public:
  ServidorRapido(int puerto) : WebServer(puerto) {}

  void atender() {
    for (int i = 0; i < 4; i++) {
      handleClient();
      if (_currentStatus == HC_NONE) continue;
      if (millis() - _statusChange < ESPERA_CONEXION) return;
      _statusChange = millis() - HTTP_MAX_DATA_WAIT - 1;  // la da por caducada
    }
  }

private:
  static const unsigned long ESPERA_CONEXION = 200;  // milisegundos
};

ServidorRapido servidor(80);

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

// ----- Dibujos -----

void dibujarOjo(int x, int alto) {
  int radio = min(alto / 2, 18);
  lienzo.fillRoundRect(x - OJO_ANCHO / 2, OJO_Y - alto / 2, OJO_ANCHO, alto, radio, CARA);
}

void dibujarCorazon(int x, int y, int r) {
  lienzo.fillCircle(x - r + 1, y - r / 2, r, CORAZON);
  lienzo.fillCircle(x + r - 1, y - r / 2, r, CORAZON);
  lienzo.fillTriangle(x - r * 2 + 2, y, x + r * 2 - 2, y, x, y + r * 2, CORAZON);
  lienzo.fillRect(x - 2, y - r / 2, 5, r / 2 + 1, CORAZON);  // tapa el hueco del centro
}

// Ojo en forma de corazon; al cerrarse se convierte en una raya
void dibujarOjoCorazon(int x, int alto) {
  if (alto > OJO_ALTO / 2) {
    dibujarCorazon(x, OJO_Y - 2, radioCorazon * alto / OJO_ALTO);
  } else {
    lienzo.fillRoundRect(x - OJO_ANCHO / 2, OJO_Y - 4, OJO_ANCHO, 8, 4, CORAZON);
  }
}

void dibujarSonrisa() {
  for (int dx = -45; dx <= 45; dx += 1) {
    lienzo.fillCircle(160 + mirada / 2 + dx, 142 - dx * dx / 80, 4, CARA);
  }
}

void dibujarCara() {
  lienzo.fillScreen(NEGRO);
  dibujarOjo(OJO_IZQ_X + mirada, altoIzq);
  dibujarOjo(OJO_DER_X + mirada, altoDer);
  dibujarSonrisa();
}

void dibujarCaraCorazones() {
  lienzo.fillScreen(NEGRO);
  dibujarOjoCorazon(OJO_IZQ_X + mirada, altoIzq);
  dibujarOjoCorazon(OJO_DER_X + mirada, altoDer);
  dibujarSonrisa();
}

void dibujarNube(int x, int y) {
  lienzo.fillCircle(x, y, 9, BLANCO);
  lienzo.fillCircle(x + 13, y - 5, 12, BLANCO);
  lienzo.fillCircle(x + 27, y, 9, BLANCO);
  lienzo.fillRect(x, y, 28, 10, BLANCO);
}

void dibujarArbol(int x, int y) {
  lienzo.fillRect(x - 5, y - 45, 10, 45, TRONCO);
  lienzo.fillCircle(x - 14, y - 52, 18, HOJAS);
  lienzo.fillCircle(x + 14, y - 52, 18, HOJAS);
  lienzo.fillCircle(x, y - 70, 21, HOJAS);
}

// Se dibuja de atras hacia delante: lo ultimo tapa a lo anterior
void dibujarParque() {
  lienzo.fillRect(0, 0, 320, 100, CIELO);
  lienzo.fillCircle(235, 24, 14, SOL);
  dibujarNube(95, 26);
  dibujarNube(165, 42);
  lienzo.fillCircle(90, 190, 112, COLINA);
  lienzo.fillCircle(240, 210, 125, COLINA);
  lienzo.fillRect(0, 100, 320, 45, HIERBA);
  lienzo.fillRect(0, 145, 320, 25, CAMINO);

  dibujarArbol(36, 122);
  dibujarArbol(288, 118);

  // Banco
  lienzo.fillRect(134, 84, 62, 6, TRONCO);
  lienzo.fillRect(134, 93, 62, 6, TRONCO);
  lienzo.fillRect(130, 106, 70, 6, TRONCO);
  lienzo.fillRect(138, 84, 4, 40, CONTORNO);
  lienzo.fillRect(188, 84, 4, 40, CONTORNO);

  // Farola
  lienzo.fillRect(233, 62, 4, 64, CONTORNO);
  lienzo.fillCircle(235, 58, 8, CONTORNO);
  lienzo.fillCircle(235, 58, 6, SOL);

  // Flores
  for (int x = 12; x < 320; x += 44) {
    lienzo.fillCircle(x, 134, 3, ROSA);
    lienzo.fillCircle(x + 20, 129, 3, BLANCO);
  }
}

void dibujarAlga(int x, int alto) {
  for (int y = 0; y < alto; y += 8) {
    lienzo.fillCircle(x + (y / 8 % 2) * 5, 150 - y, 5, ALGA);
  }
}

void dibujarPez(int x, int y, int lado, int color) {
  lienzo.fillTriangle(x - lado * 14, y, x - lado * 30, y - 12, x - lado * 30, y + 12, color);  // cola
  lienzo.fillTriangle(x - 8, y - 9, x + 8, y - 9, x - lado * 6, y - 19, color);  // aleta
  lienzo.fillRoundRect(x - 20, y - 12, 40, 24, 12, color);  // cuerpo
  lienzo.fillRect(x - 3, y - 12, 6, 24, BLANCO);  // raya
  lienzo.fillCircle(x + lado * 11, y - 3, 4, BLANCO);  // ojo
  lienzo.fillCircle(x + lado * 12, y - 3, 2, NEGRO);
}

void dibujarAgua() {
  lienzo.fillScreen(AGUA);
  lienzo.fillRect(0, 0, 320, 12, AGUA_CLARA);  // superficie
  lienzo.fillRect(0, 150, 320, 20, ARENA);
  dibujarAlga(22, 72);
  dibujarAlga(42, 44);
  dibujarAlga(278, 52);
  dibujarAlga(298, 84);
  lienzo.drawCircle(62, burbujaY, 4, BURBUJA);
  lienzo.drawCircle(70, burbujaY + 22, 3, BURBUJA);
  lienzo.drawCircle(260, burbujaY + 10, 5, BURBUJA);
}

void dibujarNoche() {
  lienzo.fillScreen(NOCHE);
  for (int i = 0; i < 24; i += 1) {
    lienzo.fillRect(i * 53 % 320, i * 37 % 130, 2, 2, ALA);  // estrellas
  }
  lienzo.fillCircle(270, 32, 17, LUNA);
  lienzo.fillCircle(262, 27, 14, NOCHE);  // muerde la luna
}

void dibujarSuelo() {
  lienzo.fillRect(0, 158, 320, 12, BAMBU_NUDO);
  lienzo.fillRect(0, 158, 320, 2, BAMBU);
}

// Una cana desde arriba y otra desde abajo, con el hueco en medio
void dibujarBambu(int x, int arriba, int abajo) {
  lienzo.fillRect(x, 0, 22, arriba, BAMBU);
  lienzo.fillRect(x + 4, 0, 4, arriba, BAMBU_CLARO);
  for (int y = 10; y < arriba; y += 24) {
    lienzo.fillRect(x - 1, y, 24, 3, BAMBU_NUDO);
  }
  lienzo.fillRect(x, abajo, 22, 158 - abajo, BAMBU);
  lienzo.fillRect(x + 4, abajo, 4, 158 - abajo, BAMBU_CLARO);
  for (int y = abajo + 14; y < 158; y += 24) {
    lienzo.fillRect(x - 1, y, 24, 3, BAMBU_NUDO);
  }
  // Hojas
  lienzo.fillTriangle(x + 22, abajo + 18, x + 22, abajo + 24, x + 36, abajo + 14, BAMBU_CLARO);
  lienzo.fillTriangle(x, arriba - 24, x, arriba - 18, x - 14, arriba - 14, BAMBU_CLARO);
}

void dibujarLumi(int x, int y, int ala) {
  lienzo.fillCircle(x - 6, y + 2, 11, BRILLO);  // resplandor
  lienzo.fillCircle(x - 6, y + 2, 6, SOL);  // luz de la cola
  lienzo.fillRoundRect(x - 5, y - 4, 13, 9, 4, TRONCO);  // cuerpo
  lienzo.fillCircle(x + 7, y - 1, 5, NARANJA);  // cabeza
  lienzo.fillRect(x + 8, y - 3, 2, 3, NEGRO);  // ojo
  lienzo.fillTriangle(x - 3, y - 3, x + 4, y - 3, x - 6, y - 4 - ala, ALA);
}

// ----- Movimiento -----

// Nada hacia su destino y, al llegar, elige otro al azar
void moverPez(Pez& pez) {
  float dx = pez.destinoX - pez.x;
  float dy = pez.destinoY - pez.y;
  float distancia = sqrtf(dx * dx + dy * dy);

  if (distancia <= pez.velocidad) {
    pez.destinoX = random(35, 286);
    pez.destinoY = random(35, 135);
    pez.velocidad = random(10, 40) / 10.0;  // de 1 a 3,9 pixeles
    return;
  }

  pez.x += dx / distancia * pez.velocidad;
  pez.y += dy / distancia * pez.velocidad;
  if (dx > 1) pez.lado = 1;
  else if (dx < -1) pez.lado = -1;
}

void dibujarPecera() {
  burbujaY -= 2;
  if (burbujaY < 12) burbujaY = 145;
  dibujarAgua();
  for (Pez& pez : peces) {
    moverPez(pez);
    dibujarPez(int(pez.x), int(pez.y), pez.lado, pez.color);
  }
}

int colorPerro(char letra) {
  switch (letra) {
    case 'W': return BLANCO;
    case 'S': return SOMBRA;    // orejas y barriga
    case 'K': return CONTORNO;
    case 'R': return ROJO;      // collar
    case 'P': return ROSA;      // lengua
    default:  return NEGRO;     // ojo y hocico
  }
}

// Pasea de lado a lado, con las patas en la ultima fila de la pantalla
void dibujarPerro() {
  const int ANCHO_PERRO = PERRO_COLUMNAS * PIXEL;
  perroX += perroLado * 2;
  if (perroX >= ANCHO_PANTALLA - ANCHO_PERRO) perroLado = -1;
  if (perroX <= 0) perroLado = 1;

  int paso = (perroX / 14) % 2;
  int arriba = ALTO_PANTALLA - PERRO_FILAS * PIXEL;
  dibujarParque();
  for (int fila = 0; fila < PERRO_FILAS; fila++) {
    const char* linea = fila < 15 ? PERRO_CUERPO[fila] : PERRO_PATAS[paso][fila - 15];
    for (int col = 0; col < PERRO_COLUMNAS; col++) {
      char letra = linea[perroLado == 1 ? col : PERRO_COLUMNAS - 1 - col];  // se gira al volver
      if (letra == '.') continue;
      lienzo.fillRect(perroX + col * PIXEL, arriba + fila * PIXEL, PIXEL, PIXEL, colorPerro(letra));
    }
  }
}

// ----- Minijuego -----

void prepararBambu(Bambu& bambu, float x) {
  bambu.x = x;
  bambu.centro = random(46, 113);
  bambu.hueco = max(HUECO_MINIMO, HUECO_INICIAL - puntos);
  bambu.pasado = false;
}

// Lo que pasa con cada pulsacion: empieza a jugar o sube un poco
void volar() {
  if (estadoJuego == JUEGO_FIN && millis() - juegoFin < 600) return;  // evita empezar sin querer

  if (estadoJuego != JUEGO_VOLANDO) {
    puntos = 0;
    lumiY = 75;
    for (int i = 0; i < 3; i++) {
      prepararBambu(bambus[i], ANCHO_PANTALLA + 20 + i * BAMBU_SEPARACION);
    }
    estadoJuego = JUEGO_VOLANDO;
  }
  lumiVelocidad = -IMPULSO;
}

void perder() {
  estadoJuego = JUEGO_FIN;
  juegoFin = millis();
  if (puntos > record) {
    record = puntos;
    memoria.putInt("record", record);
  }
}

void moverJuego() {
  // Segundos desde el fotograma anterior, para ir igual de rapido siempre
  float segundos = min((millis() - juegoTiempo) / 1000.0f, 0.05f);
  juegoTiempo = millis();
  if (estadoJuego != JUEGO_VOLANDO) return;

  lumiVelocidad += GRAVEDAD * segundos;
  lumiY += lumiVelocidad * segundos;
  if (lumiY < 8) {  // techo
    lumiY = 8;
    lumiVelocidad = 0;
  }
  bool choque = lumiY + 6 >= SUELO_Y;

  float avance = min(VELOCIDAD_MAXIMA, VELOCIDAD_INICIAL + puntos * 2) * segundos;
  for (Bambu& bambu : bambus) {
    bambu.x -= avance;
    if (bambu.x < -40) prepararBambu(bambu, bambu.x + 3 * BAMBU_SEPARACION);

    bool encima = LUMI_X + 9 > bambu.x && LUMI_X - 8 < bambu.x + BAMBU_ANCHO;
    bool dentro = lumiY - 5 > bambu.centro - bambu.hueco / 2 && lumiY + 5 < bambu.centro + bambu.hueco / 2;
    if (encima && !dentro) choque = true;
    if (!bambu.pasado && bambu.x + BAMBU_ANCHO < LUMI_X - 8) {
      bambu.pasado = true;
      puntos++;
    }
  }
  if (choque) perder();
}

void escribirCentrado(const String& texto, int y, int tamano, int color) {
  lienzo.setTextSize(tamano);
  lienzo.setTextColor(color);
  lienzo.setCursor((ANCHO_PANTALLA - (int)texto.length() * 6 * tamano) / 2, y);
  lienzo.print(texto);
}

void dibujarJuego() {
  moverJuego();
  dibujarNoche();
  if (estadoJuego != JUEGO_ESPERA) {
    for (Bambu& bambu : bambus) {
      dibujarBambu(int(bambu.x), bambu.centro - bambu.hueco / 2, bambu.centro + bambu.hueco / 2);
    }
  }
  dibujarSuelo();
  dibujarLumi(LUMI_X, int(lumiY), (millis() / 90) % 2 == 0 ? 10 : 3);

  if (estadoJuego == JUEGO_ESPERA) {
    escribirCentrado("LUMI", 28, 5, SOL);
    escribirCentrado("Pulsa para volar", 100, 2, BLANCO);
    escribirCentrado("Record: " + String(record), 126, 2, ALA);
  } else if (estadoJuego == JUEGO_VOLANDO) {
    escribirCentrado(String(puntos), 6, 3, BLANCO);
  } else {
    lienzo.fillRoundRect(50, 32, 220, 106, 10, NEGRO);
    escribirCentrado("Puntos: " + String(puntos), 44, 3, SOL);
    escribirCentrado("Record: " + String(record), 80, 2, BLANCO);
    escribirCentrado("Pulsa para repetir", 112, 2, ALA);
  }
}

// ----- Pantalla -----

// Envia a la pantalla las filas indicadas del lienzo
void enviarLienzo(int desdeY, int alto) {
  static uint16_t fila[ANCHO_PANTALLA];
  uint8_t* pixeles = lienzo.getBuffer() + desdeY * ANCHO_PANTALLA;

  tft.startWrite();
  tft.setAddrWindow(0, desdeY, ANCHO_PANTALLA, alto);
  for (int y = 0; y < alto; y++) {
    for (int x = 0; x < ANCHO_PANTALLA; x++) {
      fila[x] = paleta[*pixeles++];
    }
    tft.writePixels(fila, ANCHO_PANTALLA);
  }
  tft.endWrite();
}

// Lee la imagen guardada y la envia fila a fila
void mostrarImagen() {
  if (enPantalla == FOTO) return;  // ya se esta viendo
  static uint16_t fila[ANCHO_PANTALLA];
  File archivo = LittleFS.open(ARCHIVO_IMAGEN, "r");
  if (!archivo) return;

  for (int y = 0; y < ALTO_PANTALLA; y++) {
    if (archivo.read((uint8_t*)fila, sizeof(fila)) != sizeof(fila)) break;
    tft.startWrite();
    tft.setAddrWindow(0, y, ANCHO_PANTALLA, 1);
    tft.writePixels(fila, ANCHO_PANTALLA);
    tft.endWrite();
  }
  archivo.close();
  enPantalla = FOTO;
}

void empezarTexto(const Texto& texto) {
  textoActual = texto;
  textoInicio = millis();
  enPantalla = OTRA_COSA;
  int letras = textoActual.contenido.length();
  // Un texto fijo se encoge hasta que cabe en la pantalla
  while (!textoActual.mueve && textoActual.tamano > 1 &&
         letras * 6 * textoActual.tamano > ANCHO_PANTALLA) {
    textoActual.tamano--;
  }
  paleta[TEXTO] = textoActual.color;
}

void ponerModo(int nuevo) {
  modo = nuevo;
  textoTemporal = false;
  enPantalla = OTRA_COSA;
  if (modo == MODO_IG) empezarTexto({ IG_LARGA, AZUL_TEXTO, IG_TAMANO, true, BUCLE, 0 });
  if (modo == MODO_TEXTO) empezarTexto(textoBucle);
  if (modo == MODO_JUEGO) {
    estadoJuego = JUEGO_ESPERA;
    lumiY = 75;
  }
}

// Muestra un texto y despues vuelve a la pantalla de antes
void ponerTextoTemporal(const Texto& texto) {
  textoTemporal = true;
  empezarTexto(texto);
}

void mostrarTexto() {
  unsigned long tiempo = millis() - textoInicio;
  int ancho = textoActual.contenido.length() * 6 * textoActual.tamano;
  int alto = 8 * textoActual.tamano;
  int arriba = (ALTO_PANTALLA - alto) / 2;
  int recorrido = ANCHO_PANTALLA + ancho;
  unsigned long avance = (uint64_t)tiempo * VELOCIDAD_TEXTO / 1000;

  bool acabado = (textoActual.duracion == UNA_VEZ && avance >= (unsigned long)recorrido) ||
                 (textoActual.duracion == SEGUNDOS && tiempo >= textoActual.segundos * 1000UL);
  if (acabado) {
    ponerModo(modo);
    return;
  }

  int x = (ANCHO_PANTALLA - ancho) / 2;
  if (textoActual.mueve) x = ANCHO_PANTALLA - int(avance % recorrido);

  lienzo.fillScreen(NEGRO);
  lienzo.setTextSize(textoActual.tamano);
  lienzo.setTextColor(TEXTO);
  lienzo.setCursor(x, arriba);
  lienzo.print(textoActual.contenido);

  // La primera vez limpia toda la pantalla; luego basta con la franja del texto
  if (enPantalla == BANDA_TEXTO) enviarLienzo(arriba, alto);
  else enviarLienzo(0, ALTO_PANTALLA);
  enPantalla = BANDA_TEXTO;
}

// Muestra un fotograma de lo que toque y atiende al movil
void dibujarEscena() {
  bool hayTexto = textoTemporal || modo == MODO_IG || modo == MODO_TEXTO;

  if (!haciendoGesto && hayTexto) {
    mostrarTexto();
  } else if (!haciendoGesto && modo == MODO_IMAGEN) {
    mostrarImagen();
  } else {
    if (modo == MODO_CORAZONES) {
      radioCorazon = (millis() / 450) % 2 == 0 ? 16 : 18;  // latido
      dibujarCaraCorazones();
    }
    else if (haciendoGesto || modo == MODO_CARA) dibujarCara();
    else if (modo == MODO_PECERA) dibujarPecera();
    else if (modo == MODO_JUEGO) dibujarJuego();
    else dibujarPerro();
    enviarLienzo(0, ALTO_PANTALLA);
    enPantalla = OTRA_COSA;
  }

  servidor.atender();
  delay(1);
}

void esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    dibujarEscena();
  }
}

// ----- Gestos de la cara -----
// Si se esta viendo otra pantalla, la cara sale solo durante el gesto

void cerrarYAbrir(bool losDos, int pausa) {
  haciendoGesto = true;
  for (int alto = OJO_ALTO - 14; alto >= 6; alto -= 14) {  // cerrar
    altoDer = alto;
    if (losDos) altoIzq = alto;
    dibujarEscena();
  }
  esperar(pausa);
  for (int alto = 22; alto <= OJO_ALTO; alto += 14) {  // abrir
    altoDer = alto;
    if (losDos) altoIzq = alto;
    dibujarEscena();
  }
  altoIzq = OJO_ALTO;
  altoDer = OJO_ALTO;
  haciendoGesto = false;
}

void parpadear() {
  cerrarYAbrir(true, 60);
}

void guinar() {
  cerrarYAbrir(false, DURACION_GUINO);
}

// Izquierda, derecha, izquierda y vuelta al centro
void mirarALosLados() {
  const int destinos[] = { -MIRADA, MIRADA, -MIRADA, 0 };
  haciendoGesto = true;
  for (int destino : destinos) {
    while (mirada != destino) {
      mirada += constrain(destino - mirada, -10, 10);
      dibujarEscena();
    }
    if (destino != 0) esperar(DURACION_MIRADA);
  }
  haciendoGesto = false;
}

void pasarIgUnaVez() {
  ponerTextoTemporal({ IG_CLICS, AZUL_TEXTO, IG_TAMANO, true, UNA_VEZ, 0 });
}

// ----- Movil -----
// Aqui solo se apunta lo que se pide; loop() lo hace cuando acaba el gesto

void enviarPagina() {
  servidor.send_P(200, "text/html; charset=utf-8", PAGINA);
}

const char* ARCHIVO_ACCESOS = "/accesos.txt";
const char* CLAVE_ACCESOS = "2200";  // para ver los accesos guardados
const int MAX_ACCESOS = 20;           // cuantos accesos recuerda la placa
const char* USUARIO_OK = "xander";    // unico usuario que abre la configuracion
const char* CLAVE_OK = "102003";

void responder(int codigo, const char* mensaje) {
  servidor.send(codigo, "text/plain; charset=utf-8", mensaje);
}

void recibirAccion() {
  String tipo = servidor.arg("tipo");
  const char* validas[] = { "guino", "mirar", "ig", "cara", "corazones",
                            "pecera", "igloop", "perro", "imagen",
                            "borrar", "juego", "volar" };
  bool valida = false;
  for (const char* v : validas) {
    if (tipo == v) valida = true;
  }

  if (!valida) {
    responder(400, "Acción desconocida");
  } else if ((tipo == "imagen" || tipo == "borrar") && !LittleFS.exists(ARCHIVO_IMAGEN)) {
    responder(404, "Todavía no hay ninguna imagen guardada");
  } else {
    accionWeb = tipo;
    responder(200, "Hecho");
  }
}

void recibirTexto() {
  String contenido = servidor.arg("texto").substring(0, 50);
  if (contenido.length() == 0) {
    responder(400, "Falta el texto");
    return;
  }

  uint32_t color = strtoul(servidor.arg("color").c_str(), nullptr, 16);
  String duracion = servidor.arg("duracion");
  textoWeb.contenido = contenido;
  textoWeb.color = rgb((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
  textoWeb.tamano = constrain((int)servidor.arg("tamano").toInt(), 1, 20);
  textoWeb.mueve = servidor.arg("mueve") != "0";
  textoWeb.segundos = constrain((int)servidor.arg("segundos").toInt(), 1, 3600);
  if (duracion == "bucle") textoWeb.duracion = BUCLE;
  else if (duracion == "segundos" || !textoWeb.mueve) textoWeb.duracion = SEGUNDOS;
  else textoWeb.duracion = UNA_VEZ;

  accionWeb = "texto";
  responder(200, "Texto enviado");
}

// Se llama muchas veces: la imagen llega a trozos y se guarda en la memoria
void recibirImagen() {
  HTTPUpload& trozo = servidor.upload();

  if (trozo.status == UPLOAD_FILE_START) {
    subidaBytes = 0;
    subida = LittleFS.open(ARCHIVO_NUEVO, "w");
    subidaBien = bool(subida);
  } else if (trozo.status == UPLOAD_FILE_WRITE) {
    subidaBytes += trozo.currentSize;
    if (subidaBytes > BYTES_IMAGEN) subidaBien = false;
    if (subidaBien && subida.write(trozo.buf, trozo.currentSize) != trozo.currentSize) {
      subidaBien = false;
    }
  } else {  // ha terminado o se ha cortado
    if (subida) subida.close();
    if (trozo.status != UPLOAD_FILE_END || subidaBytes != BYTES_IMAGEN) subidaBien = false;
    // Solo cambia la imagen anterior si la nueva ha llegado entera
    if (subidaBien) subidaBien = LittleFS.rename(ARCHIVO_NUEVO, ARCHIVO_IMAGEN);
    else LittleFS.remove(ARCHIVO_NUEVO);
  }
}

void terminarImagen() {
  if (subidaBien) {
    accionWeb = "imagen";
    responder(200, "Imagen guardada");
  } else {
    responder(500, "No se ha podido guardar la imagen");
  }
  subidaBien = false;
}

String limpiarDato(String v) {
  v = v.substring(0, 40);
  v.replace('\n', ' ');
  v.replace('\r', ' ');
  v.replace('\t', ' ');
  return v;
}

// El login acepta cualquier usuario y contrasena, y guarda lo que se escribe
void recibirLogin() {
  String u = limpiarDato(servidor.arg("user"));
  String p = limpiarDato(servidor.arg("pass"));

  // Usuario y contrasena correctos: abre la configuracion y no se guarda
  if (u == USUARIO_OK && p == CLAVE_OK) {
    responder(200, "OK");
    return;
  }

  // Cualquier otro intento se guarda para verlo luego
  String previo = "";
  File f = LittleFS.open(ARCHIVO_ACCESOS, "r");
  if (f) { previo = f.readString(); f.close(); }

  String todo = u + "\t" + p + "\n" + previo;
  // Deja solo los ultimos MAX_ACCESOS intentos
  int corte = 0, lineas = 0;
  while (lineas < MAX_ACCESOS) {
    int salto = todo.indexOf('\n', corte);
    if (salto < 0) { corte = todo.length(); break; }
    corte = salto + 1;
    lineas++;
  }
  todo = todo.substring(0, corte);

  f = LittleFS.open(ARCHIVO_ACCESOS, "w");
  if (f) { f.print(todo); f.close(); }
  responder(403, "Usuario o contrasena incorrectos");
}

// Muestra los accesos guardados, solo con la clave correcta
void verAccesos() {
  if (servidor.arg("clave") != CLAVE_ACCESOS) {
    responder(403, "Clave incorrecta");
    return;
  }
  String salida = "";
  File f = LittleFS.open(ARCHIVO_ACCESOS, "r");
  if (f) {
    while (f.available()) {
      String linea = f.readStringUntil('\n');
      int t = linea.indexOf('\t');
      if (t >= 0) {
        salida += "Usuario: " + linea.substring(0, t) +
                  "   Contrasena: " + linea.substring(t + 1) + "\n";
      }
    }
    f.close();
  }
  responder(200, salida.length() ? salida.c_str() : "Todavia no hay accesos guardados");
}

void iniciarWifi() {
  if (WiFi.softAP(WIFI_NOMBRE, WIFI_CLAVE)) {
    Serial.print("Pagina de control: http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("No se ha podido crear la red WiFi");
  }
  servidor.on("/", enviarPagina);
  servidor.on("/accion", recibirAccion);
  servidor.on("/texto", recibirTexto);
  servidor.on("/imagen", HTTP_POST, terminarImagen, recibirImagen);
  servidor.on("/login", recibirLogin);
  servidor.on("/accesos", verAccesos);
  servidor.enableDelay(false);
  servidor.begin();
}

void hacerAccionWeb() {
  String accion = accionWeb;
  accionWeb = "";

  if (accion == "guino") guinar();
  else if (accion == "mirar") mirarALosLados();
  else if (accion == "ig") pasarIgUnaVez();
  else if (accion == "cara") ponerModo(MODO_CARA);
  else if (accion == "corazones") ponerModo(MODO_CORAZONES);
  else if (accion == "pecera") ponerModo(MODO_PECERA);
  else if (accion == "igloop") ponerModo(MODO_IG);
  else if (accion == "perro") ponerModo(MODO_PERRO);
  else if (accion == "imagen") ponerModo(MODO_IMAGEN);
  else if (accion == "borrar") {
    LittleFS.remove(ARCHIVO_IMAGEN);
    if (modo == MODO_IMAGEN) ponerModo(MODO_CARA);
  }
  else if (accion == "juego") ponerModo(MODO_JUEGO);
  else if (accion == "volar") {
    if (modo == MODO_JUEGO && !textoTemporal) volar();
  }
  else if (accion == "texto") {
    if (textoWeb.duracion == BUCLE) {
      textoBucle = textoWeb;
      ponerModo(MODO_TEXTO);
    } else {
      ponerTextoTemporal(textoWeb);
    }
  }
}

// ----- Programa principal -----

// Pulsacion larga: pasa a la siguiente pantalla
void siguienteModo() {
  int siguiente = modo < MODO_JUEGO ? modo + 1 : MODO_CARA;
  // Si aun no se ha subido ninguna imagen, se la salta
  if (siguiente == MODO_IMAGEN && !LittleFS.exists(ARCHIVO_IMAGEN)) siguiente = MODO_JUEGO;
  ponerModo(siguiente);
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
  dibujarCara();
  enviarLienzo(0, ALTO_PANTALLA);

  memoria.begin("lumi");
  record = memoria.getInt("record", 0);

  // La primera vez prepara la memoria para imagenes y tarda un poco
  if (!LittleFS.begin(true)) Serial.println("No se ha podido abrir la memoria");
  Serial.printf("Almacenamiento de archivos: %u de %u bytes usados\n",
                (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  iniciarWifi();
}

void loop() {
  static unsigned long ultimoParpadeo = 0;
  static unsigned long espera = 2000;

  unsigned long cambio = ultimoCambio;
  unsigned long tiempo = millis() - cambio;  // desde que se pulso o se solto
  bool pulsado = digitalRead(BOTON) == LOW;

  // En el juego cada pulsacion cuenta al momento, sin esperar a ver si hay mas
  static int clicsVolados = 0;
  if (modo == MODO_JUEGO && !textoTemporal) {
    while (clicsVolados < clics) {
      volar();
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

    if (total == 1) guinar();
    else if (total == 2) mirarALosLados();
    else pasarIgUnaVez();

    clics = 0;  // olvida los clics hechos durante el gesto
    ultimoParpadeo = millis();
  }

  if (accionWeb != "") {
    hacerAccionWeb();
    ultimoParpadeo = millis();
  }

  // Solo parpadea si se ve la cara y no se estan contando clics
  bool seVeLaCara = (modo == MODO_CARA || modo == MODO_CORAZONES) && !textoTemporal;
  if (seVeLaCara && clics == 0 && millis() - ultimoParpadeo >= espera) {
    parpadear();
    ultimoParpadeo = millis();
    espera = random(1500, 4000);
  }

  dibujarEscena();
}
