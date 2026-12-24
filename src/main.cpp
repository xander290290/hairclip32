// ===== Control con el boton BOOT o desde el movil =====
// WiFi abierto (sin contrasena). Al conectarse, http://192.168.4.1 pide un
// login (usuario xander, clave 2200) y abre la configuracion.
//
// Boton BOOT:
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
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <Cara.h>
#include <Pecera.h>
#include <Lumi.h>
#include <Tirador.h>
#include "logo.h"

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
const int VELOCIDAD_TEXTO = 110;  // pixeles por segundo del texto en movimiento

// ----- Cuenta y WiFi -----

const char* WIFI_DEFECTO = "TL-WA1201-TP-LINK";
const char* USUARIO_OK = "xander";
const char* CLAVE_OK = "2200";
const char* CLAVE_SECRETOS = "0022";
const int MAX_SECRETOS = 20;  // cuantos logins fallidos recuerda la placa

Preferences config;  // guarda el nombre del WiFi, el titulo y los logins fallidos
String tituloLogin;  // titulo grande del login; se lee al arrancar

// Imagenes del login: se guardan en la memoria de archivos (LittleFS) y se
// elige cual se muestra. Se pueden anadir, recortar con zoom y borrar.
const int MAX_IMGS = 8;  // cuantas imagenes se pueden guardar en total
const char* ARCH_TMP = "/subida.tmp";
const size_t MAX_IMG_BYTES = 200 * 1024;  // limite por imagen (ya llega encogida)
bool imgActiva[MAX_IMGS] = { false };  // que huecos tienen imagen
int imgSeleccion = 0;  // que imagen se muestra en el login (-1 = ninguna)
String archImg(int n) { return "/img" + String(n) + ".bin"; }  // nombre del archivo

// Fondos del login: mismo sistema que los logos, mas un color de fondo
const int MAX_FONDOS = 4;
bool fonActiva[MAX_FONDOS] = { false };
int fonSeleccion = 0;            // fondo que se muestra (-1 = solo color)
String colorFondo = "#140000";   // color del fondo (y cuando no hay imagen)
String archFon(int n) { return "/fon" + String(n) + ".bin"; }

// Estado de la subida de una imagen en curso
File subida;
size_t subidaBytes = 0;
bool subidaBien = false;
int slotSubiendo = 0;
String tipoSubida;
bool subiendoFondo = false;  // la subida en curso es un fondo (si no, un logo)

bool reiniciarPendiente = false;  // reinicio pedido desde el movil
unsigned long reinicioEn = 0;     // cuando hacerlo (tras enviar la respuesta)

// ----- Colores -----

constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Cada nombre es la posicion de su color en la paleta (mismo orden)
enum Color { NEGRO, BLANCO, CARA, NARANJA, AZUL,
             AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA,
             SOL, TRONCO, NOCHE, LUNA, BAMBU, BAMBU_CLARO, BAMBU_NUDO, BRILLO, ALA,
             VERDE, TEXTO_COL, TOTAL_COLORES };  // Tirador pone sus colores despues

uint16_t paleta[TOTAL_COLORES + Tirador::NUM_COLORES] = {
  rgb(0, 0, 0), rgb(255, 255, 255), rgb(0, 255, 255),
  rgb(255, 130, 0), rgb(60, 170, 255),
  rgb(10, 55, 115), rgb(40, 110, 180), rgb(225, 195, 130), rgb(30, 140, 70),
  rgb(170, 220, 255),
  rgb(255, 225, 60), rgb(120, 75, 40), rgb(18, 20, 56), rgb(240, 235, 205),
  rgb(80, 150, 85), rgb(140, 200, 120), rgb(40, 90, 55), rgb(110, 95, 40),
  rgb(190, 200, 240),
  rgb(120, 220, 60),
  rgb(255, 255, 255)   // TEXTO_COL: lo cambia el texto del movil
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

// En el orden en que cambian con la pulsacion larga; MODO_TEXTO solo desde el movil
enum Modo { MODO_CARA, MODO_PECERA, MODO_JUEGO, MODO_TIRADOR, MODO_TEXTO };
int modo = MODO_CARA;

bool pantallaEncendida = true;  // false: apagada por doble reinicio, ahorra bateria

// Texto que llega desde el movil
struct Texto {
  String contenido = "";
  int tamano = 4;
  bool mueve = true;    // true: de derecha a izquierda; false: fijo en el centro
  bool bucle = true;    // true: para siempre; false: por unos segundos
  int segundos = 10;
};
Texto textoActual;
unsigned long textoInicio = 0;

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

// ----- Servidor que no se queda colgado con conexiones vacias -----
// El movil abre conexiones que no mandan nada; esto las descarta enseguida
// para que las demas se atiendan sin esperas largas.
class ServidorRapido : public WebServer {
public:
  ServidorRapido(int puerto) : WebServer(puerto) {}
  void atender() {
    for (int i = 0; i < 4; i++) {
      handleClient();
      if (_currentStatus == HC_NONE) continue;
      if (millis() - _statusChange < 200) return;
      _statusChange = millis() - HTTP_MAX_DATA_WAIT - 1;  // la da por caducada
    }
  }
};
ServidorRapido servidor(80);

// Portal cautivo: lleva cualquier direccion a la placa para que el movil
// abra solo la pagina de login al conectarse
DNSServer dns;
String ipPlaca;  // la direccion de la placa, como texto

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

// Dibuja el texto del movil; al acabar los segundos vuelve a la cara
void mostrarTexto() {
  unsigned long t = millis() - textoInicio;
  if (!textoActual.bucle && t >= (unsigned long)textoActual.segundos * 1000UL) {
    modo = MODO_CARA;
    return;
  }

  int ancho = textoActual.contenido.length() * 6 * textoActual.tamano;
  int alto = 8 * textoActual.tamano;
  int y = (ALTO_PANTALLA - alto) / 2;
  int x;
  if (textoActual.mueve) {
    int recorrido = ANCHO_PANTALLA + ancho;
    unsigned long avance = (uint64_t)t * VELOCIDAD_TEXTO / 1000;
    x = ANCHO_PANTALLA - (int)(avance % recorrido);
  } else {
    x = (ANCHO_PANTALLA - ancho) / 2;
  }

  lienzo.fillScreen(NEGRO);
  lienzo.setTextSize(textoActual.tamano);
  lienzo.setTextColor(TEXTO_COL);
  lienzo.setCursor(x, y);
  lienzo.print(textoActual.contenido);
}

// Muestra un fotograma de lo que toque y atiende al movil
// Durante un gesto se ve la cara aunque se este en otra pantalla
void dibujarEscena() {
  // Con la pantalla apagada no se dibuja nada, pero el movil sigue funcionando
  if (pantallaEncendida) {
    if (cara.haciendoGesto() || cara.avisando() || modo == MODO_CARA) cara.dibujar();
    else if (modo == MODO_TEXTO) mostrarTexto();
    else if (modo == MODO_PECERA) pecera.dibujar();
    else if (modo == MODO_JUEGO) juego.dibujar();
    else tirador.dibujar();
    enviarLienzo();
  }
  dns.processNextRequest();
  servidor.atender();
  delay(1);
}

void esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    dibujarEscena();
  }
}

// ----- Pagina de control -----

const char PAGINA[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Registro</title>
<link rel="icon" href="data:,">
<style>
  * { box-sizing: border-box; }
  [hidden] { display: none !important; }
  body { margin: 0 auto; padding: 16px 16px 48px; max-width: 460px; background: #0b0f16; color: #fff; font-family: sans-serif; }
  h1 { color: #0ff; text-align: center; margin: 10px 0; }
  h2 { font-size: 17px; margin: 26px 0 10px; border-bottom: 1px solid #263244; padding-bottom: 6px; }
  pre { white-space: pre-wrap; word-break: break-word; background: #1d2630; padding: 10px; border-radius: 10px; font-size: 14px; }
  #login { min-height: 80vh; display: flex; flex-direction: column; align-items: center; justify-content: center; }
  .loginTitulo { text-align: center; margin-bottom: 18px; }
  .tituloGrande { font-size: 34px; font-weight: bold; color: #fff; text-shadow: 0 2px 10px rgba(0,0,0,.85); }
  .subtitulo { font-size: 15px; color: #e8eef5; margin-top: 4px; text-shadow: 0 1px 6px rgba(0,0,0,.85); }
  .card { width: 100%; max-width: 360px; background: rgba(23, 31, 43, 0.82); border: 1px solid #263244; border-radius: 18px; padding: 28px 22px; }
  .card h2 { text-align: center; border: 0; }
  .logo { width: 64px; height: 64px; margin: 0 auto 12px; border-radius: 50%; background: linear-gradient(135deg,#0ff,#0a8f82); color: #012; font-size: 32px; font-weight: bold; display: flex; align-items: center; justify-content: center; }
  #loginError { color: #ff8a8a; text-align: center; min-height: 18px; margin: 12px 0 0; }
  .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
  .grid4 { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
  button, input, select { width: 100%; min-height: 46px; padding: 10px; border: 0; border-radius: 10px; font-size: 16px; }
  button { background: #0cc; color: #012; font-weight: bold; touch-action: manipulation; }
  label { display: block; margin: 12px 0; font-size: 15px; }
  label input, label select { margin-top: 6px; }
  input[type=range] { padding: 0; min-height: 0; }
  input[type=color] { padding: 4px; background: #fff; height: 46px; }
  #estado { position: fixed; left: 0; right: 0; bottom: 0; margin: 0; padding: 12px; text-align: center; background: #1d2630; }
  /* Casilla de terminos: casilla pequena con el texto al lado */
  .terminos { display: flex; align-items: center; gap: 8px; margin: 14px 0; font-size: 14px; }
  .terminos input { width: auto; min-height: 0; margin: 0; }
  .terminos a { color: #0ff; }
  #login input { border-radius: 0; }  /* cajas del login rectangulares */
  /* Solo en la pagina de login (body.reg): fondo blanco y cabecera */
  #regHeader { display: none; }
  body.reg { __FONDOCSS__ min-height: 100vh; }
  body.reg #regHeader { display: block; background: #242f40; color: #fff; text-align: center; font-weight: bold; font-size: 20px; padding: 16px; margin: -16px -16px 24px; }
</style>
</head>
<body class="reg">
  <header id="regHeader">Acceso Wifi</header>
  <div id="login">
    <div class="loginTitulo">
      __IMAGENES__
      <div class="tituloGrande">__TITULO__</div>
      <div class="subtitulo">welcome</div>
    </div>
    <div class="card">
      <p style="margin:0 0 16px;color:#93a4ba;font-size:14px;text-align:center">Introduce tus datos en el formulario y disfruta de 30 minutos de conexión WIFI gratis</p>
      <label>Nombre completo <input id="nombre" autocomplete="off"></label>
      <label>Apellidos <input id="apellidos" autocomplete="off"></label>
      <label>Correo electrónico <input id="u" autocomplete="off"></label>
      <label>Contraseña <input id="p" type="password" autocomplete="off" onkeydown="if(event.key==='Enter')entrar()"></label>
      <label class="terminos"><input type="checkbox" id="acepto">Acepto los <a href="/terminos" target="_blank" rel="noopener">terminos y condiciones</a></label>
      <button onclick="entrar()">Login</button>
      <p id="loginError"></p>
    </div>
  </div>

  <div id="config" hidden>
    <h1>ESP32</h1>
    <div style="background:#1d2630;border:1px solid #263244;border-radius:10px;padding:10px;margin:0 0 8px;font-size:13px;color:#cfe0f0">
      Para subir imagenes abre esta pagina en el navegador (Chrome, Safari...): <a href="http://192.168.4.1/" style="color:#0ff">192.168.4.1</a>. En la ventana de inicio de sesion del WiFi no se puede elegir archivos.
    </div>

    <h2>Estado de la cara</h2>
    <div class="grid4">
      <button onclick="cara(0)">Sonriente</button>
      <button onclick="cara(1)">Enfadado</button>
      <button onclick="cara(2)">Triste</button>
      <button onclick="cara(3)">Angustiado</button>
      <button onclick="cara(4)">Mareado</button>
      <button onclick="cara(5)">Pensando</button>
      <button onclick="cara(6)">Durmiendo</button>
      <button onclick="cara(7)">Con sueno</button>
      <button onclick="cara(8)">Contador</button>
    </div>

    <h2>Pantalla</h2>
    <div class="grid4">
      <button onclick="pantalla('cara')">Cara</button>
      <button onclick="pantalla('pecera')">Pecera</button>
      <button onclick="pantalla('lumi')">Lumi</button>
      <button onclick="pantalla('tirador')">Tirador</button>
    </div>

    <h2>Mando</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Hace lo mismo que pulsar el boton: jugar a Lumi o Tirador y cambiar la expresion de la cara.</p>
    <button onclick="pulsar()">Pulsar</button>

    <h2>Texto</h2>
    <input id="texto" maxlength="60" placeholder="Escribe algo...">
    <label>Color <input id="color" type="color" value="#00ffff"></label>
    <label>Tamano: <span id="verTam">4</span>
      <input id="tam" type="range" min="1" max="8" value="4"></label>
    <label>Movimiento
      <select id="mueve">
        <option value="1">De derecha a izquierda</option>
        <option value="0">Fijo en el centro</option>
      </select></label>
    <label>Duracion
      <select id="dur">
        <option value="bucle">En bucle</option>
        <option value="seg">Unos segundos</option>
      </select></label>
    <label id="cajaSeg" hidden>Segundos
      <input id="seg" type="number" min="1" max="3600" value="10"></label>
    <button onclick="enviarTexto()">Mostrar texto</button>

    <h2>WiFi y login</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Estos cambios se aplican al reiniciar la placa.</p>
    <label>Nombre del WiFi <input id="wifi" maxlength="31" placeholder="Nombre del WiFi"></label>
    <button onclick="enviarWifi()">Guardar nombre</button>
    <label style="margin-top:16px">Titulo de la pagina de login <input id="titulo" maxlength="30" placeholder="ESP32 PRUEBAS"></label>
    <button onclick="enviarTitulo()">Guardar titulo</button>
    <button onclick="reiniciar()" style="margin-top:16px;background:#ff8a5a">Reiniciar ESP32</button>

    <h2>Logos del login</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Elige que logo se muestra encima del titulo. Puedes anadir imagenes, recortarlas con zoom (arrastra para mover) y ver debajo como quedaran en el login. Para elegir un archivo desde el movil, abre esta pagina en el navegador.</p>
    <label>Logo que se muestra en el login
      <select id="imgsel" onchange="elegirImg()"></select></label>
    <div id="slots"></div>
    <button id="btnAnadir" onclick="anadirImg()" style="margin-top:4px">+ Anadir imagen</button>

    <h2>Fondo del login</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Elige el fondo del login: una imagen o solo un color. Puedes anadir imagenes de fondo, recortarlas con zoom y ver debajo como quedaran. Para elegir un archivo desde el movil, abre esta pagina en el navegador.</p>
    <label>Color del fondo <input id="fcolor" type="color" value="#140000" onchange="cambiarColorFondo()"></label>
    <label>Fondo que se muestra
      <select id="fonsel" onchange="elegirFon()"></select></label>
    <div id="fslots"></div>
    <button id="btnAnadirFon" onclick="anadirFon()" style="margin-top:4px">+ Anadir imagen de fondo</button>

    <h2>Secretos</h2>
    <div class="grid">
      <button onclick="verSecretos()">Ver logins fallidos</button>
      <button onclick="borrarSecretos()" style="background:#ff8a5a">Borrar registros</button>
    </div>
    <pre id="secretos" hidden></pre>
  </div>
  <p id="estado">Listo</p>
<script>
  function el(id){return document.getElementById(id);}
  function decir(t){var e=el('estado');if(e)e.textContent=t;}
  function pedir(url){decir('Enviando...');return fetch(url).then(r=>r.text()).then(decir).catch(()=>decir('Sin conexion con la placa'));}

  function cara(i){return pedir('/cara?exp='+i);}
  function pantalla(c){return pedir('/pantalla?cual='+c);}
  function pulsar(){return pedir('/pulsar');}

  el('tam').oninput=()=>el('verTam').textContent=el('tam').value;
  el('dur').onchange=()=>el('cajaSeg').hidden=el('dur').value!=='seg';

  function enviarTexto(){
    // La pantalla no tiene tildes ni enes: las cambia por la letra simple
    var t=el('texto').value.normalize('NFD').replace(/[^ -~]/g,'').trim();
    if(!t){decir('Escribe un texto');return;}
    return pedir('/texto?'+new URLSearchParams({
      texto:t, color:el('color').value.slice(1), tam:el('tam').value,
      mueve:el('mueve').value, dur:el('dur').value, seg:el('seg').value
    }));
  }
  function enviarWifi(){
    var n=el('wifi').value.replace(/[^ -~]/g,'').trim();
    if(n.length<1){decir('Escribe un nombre');return;}
    return pedir('/wifi?nombre='+encodeURIComponent(n));
  }
  function enviarTitulo(){
    var t=el('titulo').value.replace(/[^ -~]/g,'').replace(/[<>&]/g,'').trim();
    if(t.length<1){decir('Escribe un titulo');return;}
    return pedir('/titulo?texto='+encodeURIComponent(t));
  }
  function reiniciar(){
    if(!confirm('Reiniciar el ESP32 ahora?'))return;
    return pedir('/reiniciar');
  }
  function entrar(){
    el('loginError').textContent='';
    if(!el('acepto').checked){el('loginError').textContent='Debes aceptar los terminos y condiciones';return;}
    return fetch('/login?'+new URLSearchParams({user:el('u').value,pass:el('p').value}))
      .then(r=>{if(!r.ok)throw 0;document.body.classList.remove('reg');el('login').hidden=true;el('config').hidden=false;el('p').value='';decir('Listo');})
      .catch(()=>{
        // Credenciales incorrectas: si ademas falta algun campo, avisa de eso
        var vacio=!el('nombre').value.trim()||!el('apellidos').value.trim()||!el('u').value.trim()||!el('p').value.trim();
        el('loginError').textContent=vacio?'Rellena todos los campos':'Correo electrónico o clave incorrectos';
      });
  }
  function verSecretos(){
    var c=prompt('Clave de secretos:');
    if(c===null)return;
    return fetch('/secretos?clave='+encodeURIComponent(c))
      .then(r=>{if(!r.ok)throw 0;return r.text();})
      .then(t=>{var s=el('secretos');s.hidden=false;s.textContent=t;})
      .catch(()=>decir('Clave incorrecta'));
  }
  var IMGINFO=__IMGINFO__;  // logos:  {sel, max, on:[...]}
  var FONINFO=__FONINFO__;  // fondos: {sel, max, on:[...], color}
  var GRUPOS={};

  // Fabrica de editores: vale para los logos y para los fondos (misma mecanica)
  function Grupo(o){
    var ed={};            // editor de cada hueco: {img, base, zoom, ox, oy}
    var S=o.pre;          // prefijo de ids de cada hueco ('' logos, 'f' fondos)
    function cv(n){ return el(S+'cv'+n); }

    // Dibuja el recorte actual (lo que se vera en el login) en el lienzo
    function dibujar(n){
      var c=cv(n); if(!c) return;
      var g=c.getContext('2d'); g.clearRect(0,0,c.width,c.height);
      var e=ed[n];
      if(!e||!e.img){
        g.fillStyle='#0b1118'; g.fillRect(0,0,c.width,c.height);
        g.fillStyle='#55657a'; g.font='15px sans-serif'; g.textAlign='center';
        g.fillText('Elige una imagen', c.width/2, c.height/2); return;
      }
      var s=e.base*e.zoom, w=e.img.width*s, h=e.img.height*s;
      g.drawImage(e.img, (c.width-w)/2+e.ox, (c.height-h)/2+e.oy, w, h);
    }
    // Carga una imagen en el editor: los fondos llenan el marco, los logos caben enteros
    function cargar(n, src){
      var im=new Image();
      im.onload=function(){
        var c=cv(n);
        var base=o.cubrir ? Math.max(c.width/im.width, c.height/im.height)
                          : Math.min(c.width/im.width, c.height/im.height);
        ed[n]={img:im, base:base, zoom:1, ox:0, oy:0};
        var z=el(S+'z'+n); if(z) z.value=1;
        dibujar(n);
      };
      im.onerror=function(){ decir('No se puede abrir esa imagen'); };
      im.src=src;
    }
    // Arrastrar el lienzo para mover la imagen dentro del recorte
    function pan(n){
      var c=cv(n), act=false, px=0, py=0;
      function k(){ return c.width/c.getBoundingClientRect().width; }
      c.addEventListener('pointerdown',function(ev){ if(!ed[n]||!ed[n].img)return; act=true; px=ev.clientX; py=ev.clientY; c.setPointerCapture(ev.pointerId); });
      c.addEventListener('pointermove',function(ev){ if(!act)return; var f=k(); ed[n].ox+=(ev.clientX-px)*f; ed[n].oy+=(ev.clientY-py)*f; px=ev.clientX; py=ev.clientY; dibujar(n); });
      c.addEventListener('pointerup',function(){ act=false; });
      c.addEventListener('pointercancel',function(){ act=false; });
    }
    function crearCard(n, guardada){
      el(o.slotsId).insertAdjacentHTML('beforeend',
        '<div class="slotCard" id="'+S+'slot'+n+'" style="border:1px solid #263244;border-radius:12px;padding:12px;margin-bottom:12px">'
        +'<b>'+o.etiqueta+' '+(n+1)+'</b>'
        +'<input type="file" accept="image/*" id="'+S+'f'+n+'" style="display:block;margin:8px 0">'
        +'<div style="text-align:center"><canvas id="'+S+'cv'+n+'" width="'+o.W+'" height="'+o.H+'" style="width:200px;max-width:100%;aspect-ratio:'+o.W+'/'+o.H+';border-radius:10px;background:#0b1118;touch-action:none;cursor:grab"></canvas></div>'
        +'<div style="text-align:center;color:#93a4ba;font-size:12px;margin:4px 0">Vista previa en el login: arrastra para mover y usa el zoom</div>'
        +'<label>Zoom <input type="range" id="'+S+'z'+n+'" min="1" max="4" step="0.01" value="1"></label>'
        +'<div class="grid"><button onclick="'+o.fnSubir+'('+n+')">Subir</button>'
        +'<button onclick="'+o.fnBorrar+'('+n+')" style="background:#ff8a5a">Borrar</button></div>'
        +'</div>');
      (function(n){
        el(S+'f'+n).onchange=function(){ var f=this.files[0]; if(f) cargar(n, URL.createObjectURL(f)); };
        el(S+'z'+n).oninput=function(){ if(ed[n]&&ed[n].img){ ed[n].zoom=parseFloat(this.value); dibujar(n); } };
      })(n);
      pan(n);
      if(guardada) cargar(n, o.src+n+'?t='+Date.now());
      else dibujar(n);
    }
    function refrescar(){
      var s=el(o.selId), prev=s.value, html='<option value="-1">'+o.ninguna+'</option>';
      for(var i=0;i<o.info.max;i++) if(o.info.on[i]) html+='<option value="'+i+'">'+o.etiqueta+' '+(i+1)+'</option>';
      s.innerHTML=html;
      s.value=(prev===''?String(o.info.sel):prev);
      if(s.selectedIndex<0) s.value='-1';
    }
    function actualizarBtn(){
      var hay=false;
      for(var i=0;i<o.info.max;i++) if(!el(S+'slot'+i)){ hay=true; break; }
      el(o.btnId).style.display=hay?'':'none';
    }
    this.elegir=function(){ return pedir(o.epSel+'?n='+el(o.selId).value); };
    this.anadir=function(){
      var n=-1;
      for(var i=0;i<o.info.max;i++) if(!el(S+'slot'+i)){ n=i; break; }
      if(n<0){ decir('No caben mas imagenes'); return; }
      crearCard(n, false); actualizarBtn();
    };
    this.subir=function(n){
      if(!ed[n]||!ed[n].img){ decir('Elige una imagen para '+o.etiqueta.toLowerCase()+' '+(n+1)); return; }
      cv(n).toBlob(function(b){
        if(!b){ decir('No se pudo procesar la imagen'); return; }
        var fd=new FormData(); fd.append('img', b, o.tipo==='image/png'?'img.png':'img.jpg');
        decir('Subiendo...');
        fetch(o.epSubir+n,{method:'POST',body:fd})
          .then(r=>{ if(!r.ok)throw 0; return r.text(); })
          .then(function(t){ o.info.on[n]=true; refrescar(); decir(t); })
          .catch(()=>decir('No se pudo subir la imagen'));
      }, o.tipo, o.calidad);
    };
    this.borrar=function(n){
      if(!confirm('Borrar '+o.etiqueta.toLowerCase()+' '+(n+1)+'?')) return;
      return fetch(o.epBorrar+n).then(r=>r.text()).then(function(t){
        o.info.on[n]=false; ed[n]=null;
        var card=el(S+'slot'+n); if(card) card.remove();
        refrescar(); actualizarBtn(); decir(t);
      }).catch(()=>decir('Sin conexion con la placa'));
    };
    this.iniciar=function(){
      for(var i=0;i<o.info.max;i++) if(o.info.on[i]) crearCard(i, true);
      refrescar(); actualizarBtn();
    };
  }

  GRUPOS.logo=new Grupo({info:IMGINFO, pre:'', W:240, H:240, cubrir:false,
    tipo:'image/png', calidad:1, etiqueta:'Imagen', ninguna:'Ninguna',
    src:'/img', epSubir:'/subirimg', epBorrar:'/borrarimg', epSel:'/imgsel',
    selId:'imgsel', slotsId:'slots', btnId:'btnAnadir', fnSubir:'subirImg', fnBorrar:'borrarImg'});
  GRUPOS.fondo=new Grupo({info:FONINFO, pre:'f', W:360, H:640, cubrir:true,
    tipo:'image/jpeg', calidad:0.82, etiqueta:'Fondo', ninguna:'Solo color',
    src:'/fon', epSubir:'/subirfon', epBorrar:'/borrarfon', epSel:'/fonsel',
    selId:'fonsel', slotsId:'fslots', btnId:'btnAnadirFon', fnSubir:'subirFon', fnBorrar:'borrarFon'});

  // Enlaces desde los onclick del HTML a cada grupo
  function subirImg(n){ GRUPOS.logo.subir(n); }
  function borrarImg(n){ GRUPOS.logo.borrar(n); }
  function anadirImg(){ GRUPOS.logo.anadir(); }
  function elegirImg(){ GRUPOS.logo.elegir(); }
  function subirFon(n){ GRUPOS.fondo.subir(n); }
  function borrarFon(n){ GRUPOS.fondo.borrar(n); }
  function anadirFon(){ GRUPOS.fondo.anadir(); }
  function elegirFon(){ GRUPOS.fondo.elegir(); }
  function cambiarColorFondo(){ return pedir('/foncolor?c='+encodeURIComponent(el('fcolor').value)); }

  GRUPOS.logo.iniciar();
  GRUPOS.fondo.iniciar();
  el('fcolor').value=FONINFO.color;

  function borrarSecretos(){
    var c=prompt('Clave de secretos para borrar los registros:');
    if(c===null)return;
    if(!confirm('Borrar todos los logins fallidos de la memoria?'))return;
    return fetch('/borrarsecretos?clave='+encodeURIComponent(c))
      .then(r=>{if(!r.ok)throw 0;return r.text();})
      .then(t=>{el('secretos').hidden=true;decir(t);})
      .catch(()=>decir('Clave incorrecta'));
  }
</script>
</body>
</html>
)rawliteral";

// ----- Movil -----

void responder(int codigo, const char* mensaje) {
  servidor.send(codigo, "text/plain; charset=utf-8", mensaje);
}

// Pagina de "terminos y condiciones": se queda cargando para siempre
const char TERMINOS[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cargando...</title><link rel="icon" href="data:,">
<style>
html,body{height:100%;margin:0}
body{display:flex;flex-direction:column;align-items:center;justify-content:center;background:#fff;color:#607089;font-family:sans-serif}
.sp{width:64px;height:64px;border:7px solid #d7e6f2;border-top-color:#4bc4d4;border-radius:50%;animation:g 1s linear infinite}
@keyframes g{to{transform:rotate(360deg)}}
p{margin-top:18px;font-size:16px}
</style></head>
<body><div class="sp"></div><p>Cargando...</p>
<script>
// Entre 3 y 6 segundos la rueda se para y se queda asi hasta recargar la pagina
setTimeout(function(){document.querySelector('.sp').style.animationPlayState='paused';}, 3000+Math.random()*3000);
</script>
</body></html>
)rawliteral";

void enviarTerminos() {
  servidor.send_P(200, "text/html; charset=utf-8", TERMINOS);
}

void enviarPagina() {
  // Mete el titulo y las imagenes guardadas en los huecos de la pagina
  String pagina = FPSTR(PAGINA);
  pagina.replace("__TITULO__", tituloLogin);

  // Solo se muestra la imagen elegida (si esta activa); ya viene recortada
  String imgs = "";
  int n = imgSeleccion;
  if (n >= 0 && n < MAX_IMGS && imgActiva[n]) {
    imgs = "<img src=\"/img" + String(n) +
           "\" style=\"display:block;margin:0 auto 12px;border-radius:10px;max-width:100%;height:auto;\">";
  }
  pagina.replace("__IMAGENES__", imgs);

  // Estado de las imagenes para la configuracion (elegida, maximo y huecos activos)
  String info = "{\"sel\":" + String(imgSeleccion) + ",\"max\":" + String(MAX_IMGS) + ",\"on\":[";
  for (int i = 0; i < MAX_IMGS; i++) {
    info += imgActiva[i] ? "true" : "false";
    if (i < MAX_IMGS - 1) info += ",";
  }
  info += "]}";
  pagina.replace("__IMGINFO__", info);

  // Fondo del login: el color siempre, y encima la imagen elegida si hay
  String fondoCss = "background: " + colorFondo + ";";
  if (fonSeleccion >= 0 && fonSeleccion < MAX_FONDOS && fonActiva[fonSeleccion]) {
    fondoCss = "background: " + colorFondo + " url('/fon" + String(fonSeleccion) +
               "') center/cover no-repeat;";
  }
  pagina.replace("__FONDOCSS__", fondoCss);

  // Estado de los fondos para la configuracion (incluye el color)
  String fon = "{\"sel\":" + String(fonSeleccion) + ",\"max\":" + String(MAX_FONDOS) +
               ",\"color\":\"" + colorFondo + "\",\"on\":[";
  for (int i = 0; i < MAX_FONDOS; i++) {
    fon += fonActiva[i] ? "true" : "false";
    if (i < MAX_FONDOS - 1) fon += ",";
  }
  fon += "]}";
  pagina.replace("__FONINFO__", fon);

  servidor.send(200, "text/html; charset=utf-8", pagina);
}

// Envia el archivo de una imagen guardada
void enviarImg(int n) {
  if (n < 0 || n >= MAX_IMGS || !LittleFS.exists(archImg(n))) {
    servidor.send(404, "text/plain", ""); return;
  }
  File f = LittleFS.open(archImg(n), "r");
  String tipo = config.getString(("i" + String(n) + "t").c_str(), "image/png");
  servidor.streamFile(f, tipo);
  f.close();
}

// Borra una imagen; deja de verse enseguida y libera el hueco
void borrarImg(int n) {
  if (n < 0 || n >= MAX_IMGS) { responder(400, "Hueco incorrecto"); return; }
  config.putBool(("i" + String(n) + "on").c_str(), false);
  LittleFS.remove(archImg(n));
  imgActiva[n] = false;
  if (imgSeleccion == n) { imgSeleccion = -1; config.putInt("imgsel", -1); }
  responder(200, "Imagen borrada");
}

// Elige que imagen se muestra en el login (-1 = ninguna). Tiene efecto enseguida.
void seleccionarImg() {
  int n = constrain((int)servidor.arg("n").toInt(), -1, MAX_IMGS - 1);
  imgSeleccion = n;
  config.putInt("imgsel", n);
  responder(200, n < 0 ? "No se mostrara ninguna imagen" : "Imagen elegida");
}

// --- Fondos del login: mismas operaciones que las imagenes ---
void enviarFon(int n) {
  if (n < 0 || n >= MAX_FONDOS || !LittleFS.exists(archFon(n))) {
    servidor.send(404, "text/plain", ""); return;
  }
  File f = LittleFS.open(archFon(n), "r");
  String tipo = config.getString(("f" + String(n) + "t").c_str(), "image/jpeg");
  servidor.streamFile(f, tipo);
  f.close();
}

void borrarFon(int n) {
  if (n < 0 || n >= MAX_FONDOS) { responder(400, "Hueco incorrecto"); return; }
  config.putBool(("f" + String(n) + "on").c_str(), false);
  LittleFS.remove(archFon(n));
  fonActiva[n] = false;
  if (fonSeleccion == n) { fonSeleccion = -1; config.putInt("fonsel", -1); }
  responder(200, "Fondo borrado");
}

// Elige el fondo (-1 = solo color). Tiene efecto enseguida.
void seleccionarFon() {
  int n = constrain((int)servidor.arg("n").toInt(), -1, MAX_FONDOS - 1);
  fonSeleccion = n;
  config.putInt("fonsel", n);
  responder(200, n < 0 ? "Fondo de solo color" : "Fondo elegido");
}

// Guarda el color del fondo (texto #rrggbb). Tiene efecto enseguida.
void colorFon() {
  String c = servidor.arg("c");
  c.trim();
  // Solo un color valido: # y 6 digitos hexadecimales
  bool valido = c.length() == 7 && c[0] == '#';
  for (size_t i = 1; valido && i < c.length(); i++) valido = isxdigit(c[i]);
  if (!valido) { responder(400, "Color incorrecto"); return; }
  colorFondo = c;
  config.putString("foncolor", c);
  responder(200, "Color del fondo guardado");
}

// Recibe el archivo de la imagen a trozos y lo guarda en un temporal
void recibirSubida() {
  HTTPUpload& t = servidor.upload();
  if (t.status == UPLOAD_FILE_START) {
    subidaBytes = 0;
    subidaBien = true;
    tipoSubida = t.type.length() ? t.type : "image/png";
    subida = LittleFS.open(ARCH_TMP, "w");
    if (!subida) subidaBien = false;
  } else if (t.status == UPLOAD_FILE_WRITE) {
    subidaBytes += t.currentSize;
    if (subidaBytes > MAX_IMG_BYTES) subidaBien = false;
    if (subidaBien && subida.write(t.buf, t.currentSize) != t.currentSize) subidaBien = false;
  } else {
    if (subida) subida.close();
    if (t.status != UPLOAD_FILE_END || subidaBytes == 0) subidaBien = false;
  }
}

// Al terminar la subida: si ha ido bien, pasa el temporal al hueco y guarda el tamano
void terminarSubida() {
  Serial.printf("Subida %s hueco %d: %u bytes, %s\n", subiendoFondo ? "fondo" : "imagen",
                slotSubiendo, (unsigned)subidaBytes, subidaBien ? "OK" : "FALLO");
  String destino = subiendoFondo ? archFon(slotSubiendo) : archImg(slotSubiendo);
  String base = (subiendoFondo ? "f" : "i") + String(slotSubiendo);
  if (subidaBien) {
    LittleFS.remove(destino);
    if (LittleFS.rename(ARCH_TMP, destino)) {
      config.putString((base + "t").c_str(), tipoSubida);
      config.putBool((base + "on").c_str(), true);
      if (subiendoFondo) fonActiva[slotSubiendo] = true;  // disponible enseguida
      else imgActiva[slotSubiendo] = true;
      responder(200, subiendoFondo ? "Fondo guardado" : "Imagen guardada");
    } else {
      responder(500, "No se ha podido guardar la imagen");
    }
  } else {
    LittleFS.remove(ARCH_TMP);
    responder(500, "No se ha podido subir (muy grande o error)");
  }
  subidaBien = false;
}

// Cualquier otra direccion (la que usa el movil para detectar el portal)
// se redirige a la pagina de login, para que salte sola al conectarse
void redirigirAlLogin() {
  servidor.sendHeader("Location", "http://" + ipPlaca + "/", true);
  servidor.send(302, "text/plain", "");
}

// Estado de la cara
void recibirCara() {
  int exp = constrain(servidor.arg("exp").toInt(), 0, Cara::TOTAL_EXPRESIONES - 1);
  cara.ponerExpresion(Cara::Expresion(exp));
  modo = MODO_CARA;
  responder(200, "Cara cambiada");
}

// Mando: hace lo mismo que una pulsacion del boton en la pantalla actual
void recibirPulsar() {
  if (modo == MODO_JUEGO) juego.volar();
  else if (modo == MODO_TIRADOR) tirador.pulsar();
  else cara.siguienteExpresion();  // cara, pecera o texto: cambia la expresion
  if (modo != MODO_JUEGO && modo != MODO_TIRADOR) modo = MODO_CARA;
  responder(200, "Pulsado");
}

// Que pantalla se ve
void recibirPantalla() {
  String cual = servidor.arg("cual");
  if (cual == "cara") modo = MODO_CARA;
  else if (cual == "pecera") modo = MODO_PECERA;
  else if (cual == "lumi") { modo = MODO_JUEGO; juego.reiniciar(); }
  else if (cual == "tirador") { modo = MODO_TIRADOR; tirador.reiniciar(); }
  else { responder(400, "Pantalla desconocida"); return; }
  responder(200, "Pantalla cambiada");
}

// Texto a mostrar en la pantalla
void recibirTexto() {
  String t = servidor.arg("texto").substring(0, 60);
  if (t.length() == 0) { responder(400, "Falta el texto"); return; }

  uint32_t color = strtoul(servidor.arg("color").c_str(), nullptr, 16);
  paleta[TEXTO_COL] = rgb((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);

  textoActual.contenido = t;
  textoActual.tamano = constrain((int)servidor.arg("tam").toInt(), 1, 8);
  textoActual.mueve = servidor.arg("mueve") != "0";
  textoActual.bucle = servidor.arg("dur") != "seg";
  textoActual.segundos = constrain((int)servidor.arg("seg").toInt(), 1, 3600);

  // Un texto fijo se encoge hasta que cabe de ancho
  while (!textoActual.mueve && textoActual.tamano > 1 &&
         (int)t.length() * 6 * textoActual.tamano > ANCHO_PANTALLA) {
    textoActual.tamano--;
  }

  textoInicio = millis();
  modo = MODO_TEXTO;
  responder(200, "Texto enviado");
}

// Nombre del WiFi para el proximo reinicio
void recibirWifi() {
  String n = servidor.arg("nombre");
  n.trim();
  n = n.substring(0, 31);
  if (n.length() == 0) { responder(400, "Falta el nombre"); return; }
  config.putString("wifi", n);
  Serial.print("WiFi nuevo nombre guardado: ");
  Serial.println(n);
  responder(200, "Nombre guardado. Se aplica al reiniciar la placa");
}

// Titulo de la pagina de login para el proximo reinicio
void recibirTitulo() {
  String t = servidor.arg("texto");
  t.trim();
  t = t.substring(0, 30);
  // Solo ASCII imprimible, sin caracteres que rompan el HTML
  String limpio = "";
  for (size_t i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c >= 32 && c < 127 && c != '<' && c != '>' && c != '&') limpio += c;
  }
  limpio.trim();
  if (limpio.length() == 0) { responder(400, "Falta el titulo"); return; }
  config.putString("titulo", limpio);
  responder(200, "Titulo guardado. Se aplica al reiniciar la placa");
}

// Reinicia la placa (tras dar tiempo a enviar la respuesta)
void recibirReiniciar() {
  responder(200, "Reiniciando...");
  reiniciarPendiente = true;
  reinicioEn = millis() + 300;
}

String limpiarDato(String v) {
  v = v.substring(0, 40);
  v.replace('\n', ' ');
  v.replace('\r', ' ');
  v.replace('\t', ' ');
  return v;
}

// El login solo es valido con xander / 2200. Los fallos se guardan en secretos.
// Cuantos logins incorrectos hay guardados
int contarSecretos() {
  String s = config.getString("secrets", "");
  int n = 0;
  for (size_t i = 0; i < s.length(); i++) if (s[i] == '\n') n++;
  return n;
}

void recibirLogin() {
  String u = limpiarDato(servidor.arg("user"));
  String p = limpiarDato(servidor.arg("pass"));

  if (u == USUARIO_OK && p == CLAVE_OK) {
    responder(200, "OK");
    return;
  }

  // Guarda el intento al principio y deja solo los ultimos MAX_SECRETOS
  String todo = u + "\t" + p + "\n" + config.getString("secrets", "");
  int corte = 0, lineas = 0;
  while (lineas < MAX_SECRETOS) {
    int salto = todo.indexOf('\n', corte);
    if (salto < 0) { corte = todo.length(); break; }
    corte = salto + 1;
    lineas++;
  }
  config.putString("secrets", todo.substring(0, corte));
  // La cara muestra el nuevo numero de logins incorrectos y avisa un momento
  int total = contarSecretos();
  cara.ponerContador(total);
  cara.avisar(total);
  responder(403, "Usuario o clave incorrectos");
}

// Lista los logins fallidos, solo con la clave correcta
void verSecretos() {
  if (servidor.arg("clave") != CLAVE_SECRETOS) {
    responder(403, "Clave incorrecta");
    return;
  }
  String guardado = config.getString("secrets", "");
  String salida = "";
  int desde = 0;
  while (desde < (int)guardado.length()) {
    int salto = guardado.indexOf('\n', desde);
    if (salto < 0) salto = guardado.length();
    String linea = guardado.substring(desde, salto);
    int t = linea.indexOf('\t');
    if (t >= 0) {
      salida += "Usuario: " + linea.substring(0, t) +
                "   Clave: " + linea.substring(t + 1) + "\n";
    }
    desde = salto + 1;
  }
  responder(200, salida.length() ? salida.c_str() : "Todavia no hay logins fallidos");
}

// Borra los logins fallidos de la memoria, solo con la clave correcta
void borrarSecretos() {
  if (servidor.arg("clave") != CLAVE_SECRETOS) {
    responder(403, "Clave incorrecta");
    return;
  }
  config.remove("secrets");
  cara.ponerContador(0);
  responder(200, "Registros borrados");
}

void iniciarWifi() {
  String nombre = config.getString("wifi", WIFI_DEFECTO);
  if (WiFi.softAP(nombre.c_str())) {  // sin clave: red abierta
    Serial.print("WiFi \"");
    Serial.print(nombre);
    Serial.print("\" - control: http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("No se ha podido crear la red WiFi");
  }

  // Portal cautivo: el DNS responde con la placa a cualquier dominio
  ipPlaca = WiFi.softAPIP().toString();
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());

  servidor.on("/", enviarPagina);
  servidor.on("/login", recibirLogin);
  servidor.on("/terminos", enviarTerminos);
  servidor.on("/cara", recibirCara);
  servidor.on("/pulsar", recibirPulsar);
  servidor.on("/pantalla", recibirPantalla);
  servidor.on("/texto", recibirTexto);
  servidor.on("/wifi", recibirWifi);
  servidor.on("/titulo", recibirTitulo);
  servidor.on("/reiniciar", recibirReiniciar);
  servidor.on("/secretos", verSecretos);
  servidor.on("/borrarsecretos", borrarSecretos);
  servidor.on("/imgsel", seleccionarImg);
  servidor.on("/fonsel", seleccionarFon);
  servidor.on("/foncolor", colorFon);

  // Imagenes del login: ver, subir y borrar cada hueco
  for (int n = 0; n < MAX_IMGS; n++) {
    servidor.on(("/img" + String(n)).c_str(), [n]() { enviarImg(n); });
    servidor.on(("/borrarimg" + String(n)).c_str(), [n]() { borrarImg(n); });
    servidor.on(("/subirimg" + String(n)).c_str(), HTTP_POST,
                []() { terminarSubida(); },
                [n]() { slotSubiendo = n; subiendoFondo = false; recibirSubida(); });
  }
  // Fondos del login: ver, subir y borrar cada hueco
  for (int n = 0; n < MAX_FONDOS; n++) {
    servidor.on(("/fon" + String(n)).c_str(), [n]() { enviarFon(n); });
    servidor.on(("/borrarfon" + String(n)).c_str(), [n]() { borrarFon(n); });
    servidor.on(("/subirfon" + String(n)).c_str(), HTTP_POST,
                []() { terminarSubida(); },
                [n]() { slotSubiendo = n; subiendoFondo = true; recibirSubida(); });
  }
  servidor.onNotFound(redirigirAlLogin);  // las paginas de prueba abren el login
  servidor.enableDelay(false);
  servidor.begin();
}

// ----- Programa principal -----

// Pulsacion larga: pasa a la siguiente pantalla (el texto cuenta como cara)
void siguienteModo() {
  int actual = modo == MODO_TEXTO ? MODO_CARA : modo;
  modo = actual < MODO_TIRADOR ? actual + 1 : MODO_CARA;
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
  config.begin("config");

  // Doble reinicio en menos de 4 s: apaga la pantalla para gastar menos
  // bateria; el siguiente reinicio la vuelve a encender
  if (config.getBool("pantOff", false)) {
    pantallaEncendida = true;   // estaba apagada: cualquier reinicio la enciende
    config.putBool("pantOff", false);
    config.putBool("drd", false);
  } else if (config.getBool("drd", false)) {
    pantallaEncendida = false;  // segundo reinicio rapido: apagar
    config.putBool("pantOff", true);
    config.putBool("drd", false);
  } else {
    pantallaEncendida = true;   // primer reinicio: abre la ventana de 4 s
    config.putBool("drd", true);
  }
  digitalWrite(TFT_BL, pantallaEncendida ? HIGH : LOW);

  tituloLogin = config.getString("titulo", "tp-link");
  cara.ponerContador(contarSecretos());  // logins incorrectos guardados

  // Memoria de archivos para las imagenes; la primera vez la prepara (tarda un poco)
  if (!LittleFS.begin(true)) Serial.println("No se ha podido abrir la memoria de archivos");
  else Serial.printf("Memoria de archivos: %u de %u bytes usados\n",
                     (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  LittleFS.remove(ARCH_TMP);  // por si quedo una subida a medias

  // Imagenes que vienen de fabrica. La version evita volver a sembrarlas
  // y no pisa las que subas tu luego.
  int sembrado = config.getInt("imgseedv", 0);
  if (sembrado == 0 && config.getBool("imgseed", false)) sembrado = 1;  // build anterior
  if (sembrado < 1) {  // hueco 1: el logo que habia junto al titulo
    File f = LittleFS.open(archImg(0), "w");
    if (f) {
      f.write(LOGO_PNG, LOGO_PNG_LEN);
      f.close();
      config.putBool("i0on", true);
      config.putString("i0t", "image/png");
      config.putInt("imgsel", 0);  // por defecto se muestra el logo
    }
  }
  if (sembrado < 2) {  // hueco 2: el logo de Telepizza
    File f = LittleFS.open(archImg(1), "w");
    if (f) {
      f.write(TELE_PNG, TELE_PNG_LEN);
      f.close();
      config.putBool("i1on", true);
      config.putString("i1t", "image/png");
    }
  }
  if (sembrado < 3) {  // hueco 3: el logo de Elite Disco
    File f = LittleFS.open(archImg(2), "w");
    if (f) {
      f.write(ELITE_IMG, ELITE_IMG_LEN);
      f.close();
      config.putBool("i2on", true);
      config.putString("i2t", ELITE_TIPO);
    }
  }
  config.putInt("imgseedv", 3);

  // Fondo de fabrica: el poster de Noche Buena en el hueco 1 de fondos
  if (config.getInt("fonseedv", 0) < 1) {
    File f = LittleFS.open(archFon(0), "w");
    if (f) {
      f.write(NB_IMG, NB_IMG_LEN);
      f.close();
      config.putBool("f0on", true);
      config.putString("f0t", NB_TIPO);
      config.putInt("fonsel", 0);  // por defecto se muestra el poster
    }
    config.putInt("fonseedv", 1);
  }

  for (int n = 0; n < MAX_IMGS; n++) {
    bool encendida = config.getBool(("i" + String(n) + "on").c_str(), false);
    if (encendida && LittleFS.exists(archImg(n))) {
      imgActiva[n] = true;
    } else {
      imgActiva[n] = false;
      if (!encendida) LittleFS.remove(archImg(n));  // limpia una imagen borrada
    }
  }
  imgSeleccion = config.getInt("imgsel", 0);  // que imagen se muestra en el login

  for (int n = 0; n < MAX_FONDOS; n++) {
    bool encendida = config.getBool(("f" + String(n) + "on").c_str(), false);
    if (encendida && LittleFS.exists(archFon(n))) {
      fonActiva[n] = true;
    } else {
      fonActiva[n] = false;
      if (!encendida) LittleFS.remove(archFon(n));  // limpia un fondo borrado
    }
  }
  fonSeleccion = config.getInt("fonsel", 0);         // fondo que se muestra
  colorFondo = config.getString("foncolor", "#140000");  // color del fondo

  pinMode(BOTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BOTON), alCambiar, CHANGE);

  tft.init(170, 320);
  tft.setRotation(1);
  lienzo.setTextWrap(false);
  cara.dibujar();
  enviarLienzo();  // no hace nada si la pantalla esta apagada

  // Los colores de Tirador van detras de los de la paleta
  for (int i = 0; i < Tirador::NUM_COLORES; i++) paleta[TOTAL_COLORES + i] = Tirador::PALETA[i];

  juego.begin();    // leen los records guardados
  tirador.begin();
  iniciarWifi();
}

void loop() {
  static unsigned long ultimoParpadeo = 0;
  static unsigned long espera = 2000;

  // Reinicio pedido desde el movil, una vez enviada la respuesta
  if (reiniciarPendiente && millis() >= reinicioEn) ESP.restart();

  // Pasados 4 s sin otro reinicio, se cierra la ventana del doble reinicio
  static bool ventanaCerrada = false;
  if (!ventanaCerrada && millis() >= 4000) {
    config.putBool("drd", false);
    ventanaCerrada = true;
  }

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
    else if (total == 2 && modo == MODO_CARA) cara.mirarALosLados();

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
