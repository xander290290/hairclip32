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

// Imagenes del login: hasta 3 guardadas en la memoria de archivos (LittleFS).
// Lo que habia al arrancar es lo que se muestra; subir o borrar se aplica al reiniciar.
const char* ARCH_IMG[3] = { "/img0.bin", "/img1.bin", "/img2.bin" };
const char* ARCH_TMP = "/subida.tmp";
const size_t MAX_IMG_BYTES = 200 * 1024;  // limite por imagen (ya llega encogida)
bool imgActiva[3] = { false, false, false };
int imgW[3] = { 0, 0, 0 };  // ancho/alto elegidos; 0 = tal cual (mantiene proporciones)
int imgH[3] = { 0, 0, 0 };

// Estado de la subida de una imagen en curso
File subida;
size_t subidaBytes = 0;
bool subidaBien = false;
int slotSubiendo = 0;
String tipoSubida;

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
  .tituloGrande { font-size: 34px; font-weight: bold; color: #0a2540; }
  .subtitulo { font-size: 15px; color: #2b4a66; margin-top: 4px; }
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
  body.reg { background: #fff; }
  body.reg #regHeader { display: block; background: #242f40; color: #fff; text-align: center; font-weight: bold; font-size: 20px; padding: 16px; margin: -16px -16px 24px; }
</style>
</head>
<body class="reg">
  <header id="regHeader">Acceso Wifi</header>
  <div id="login">
    <div class="loginTitulo">
      __IMAGENES__
      <div style="display:flex;align-items:center;justify-content:center;gap:12px">
        <img src="data:image/png;base64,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" alt="logo" width="56" height="56" style="display:block;flex:0 0 auto">
        <div class="tituloGrande">__TITULO__</div>
      </div>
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

    <h2>Imagenes del login</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Se muestran encima del titulo. Subir o borrar se aplica al reiniciar la placa.</p>
    <div id="slots"></div>

    <h2>Secretos</h2>
    <div class="grid">
      <button onclick="verSecretos()">Ver logins fallidos</button>
      <button onclick="borrarSecretos()" style="background:#ff8a5a">Borrar registros</button>
    </div>
    <pre id="secretos" hidden></pre>
  </div>
<script>
  function el(id){return document.getElementById(id);}
  function decir(t){el('estado').textContent=t;}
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
  function crearSlots(){
    var cont=el('slots');
    for(var n=0;n<3;n++){
      cont.insertAdjacentHTML('beforeend',
        '<div style="border:1px solid #263244;border-radius:12px;padding:12px;margin-bottom:12px">'
        +'<b>Imagen '+(n+1)+'</b>'
        +'<input type="file" accept="image/*" id="f'+n+'" style="margin-top:8px">'
        +'<label>Ajuste<select id="a'+n+'">'
        +'<option value="orig">Tal cual (mantiene proporciones)</option>'
        +'<option value="cust">Ancho y alto a mi gusto</option></select></label>'
        +'<div id="d'+n+'" hidden class="grid">'
        +'<label>Ancho<input type="number" id="w'+n+'" min="1" max="320" value="120"></label>'
        +'<label>Alto<input type="number" id="h'+n+'" min="1" max="170" value="120"></label></div>'
        +'<div class="grid"><button onclick="subirImg('+n+')">Subir</button>'
        +'<button onclick="borrarImg('+n+')" style="background:#ff8a5a">Borrar</button></div>'
        +'</div>');
      el('a'+n).onchange=(function(n){return function(){el('d'+n).hidden=el('a'+n).value!=='cust';};})(n);
    }
  }
  crearSlots();

  function subirImg(n){
    var f=el('f'+n).files[0];
    if(!f){decir('Elige una imagen');return;}
    var cust=el('a'+n).value==='cust';
    // La imagen se encoge aqui, en el movil, para que llegue pequena a la placa
    var img=new Image();
    img.onload=function(){
      var w,h;
      if(cust){
        w=Math.min(320,Math.max(1,parseInt(el('w'+n).value)||120));
        h=Math.min(170,Math.max(1,parseInt(el('h'+n).value)||120));
      } else {
        var s=Math.min(1,240/img.width);  // tal cual: cabe en la caja, sin deformar
        w=Math.max(1,Math.round(img.width*s));
        h=Math.max(1,Math.round(img.height*s));
      }
      var c=document.createElement('canvas'); c.width=w; c.height=h;
      c.getContext('2d').drawImage(img,0,0,w,h);
      c.toBlob(function(b){
        if(!b){decir('No se pudo procesar la imagen');return;}
        var fd=new FormData(); fd.append('img',b,'img.png');
        decir('Subiendo...');
        fetch('/subirimg'+n+'?w='+(cust?w:0)+'&h='+(cust?h:0),{method:'POST',body:fd})
          .then(r=>r.text()).then(decir).catch(()=>decir('No se pudo subir la imagen'));
      },'image/png');
    };
    img.onerror=function(){decir('No se puede abrir esa imagen');};
    img.src=URL.createObjectURL(f);
  }
  function borrarImg(n){
    if(!confirm('Borrar la imagen '+(n+1)+'?'))return;
    return pedir('/borrarimg'+n);
  }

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

  String imgs = "";
  for (int n = 0; n < 3; n++) {
    if (!imgActiva[n]) continue;
    String est = "display:block;margin:0 auto 12px;border-radius:10px;";
    if (imgW[n] > 0 && imgH[n] > 0) {  // ancho y alto a gusto (puede deformar)
      est += "width:" + String(imgW[n]) + "px;height:" + String(imgH[n]) + "px;object-fit:fill;";
    } else {  // tal cual: cabe en la caja sin deformarse
      est += "max-width:100%;height:auto;";
    }
    imgs += "<img src=\"/img" + String(n) + "\" style=\"" + est + "\">";
  }
  pagina.replace("__IMAGENES__", imgs);

  servidor.send(200, "text/html; charset=utf-8", pagina);
}

// Envia el archivo de una imagen guardada
void enviarImg(int n) {
  if (!LittleFS.exists(ARCH_IMG[n])) { servidor.send(404, "text/plain", ""); return; }
  File f = LittleFS.open(ARCH_IMG[n], "r");
  String tipo = config.getString(("i" + String(n) + "t").c_str(), "image/png");
  servidor.streamFile(f, tipo);
  f.close();
}

// Borra una imagen; deja de verse al reiniciar (hasta entonces sigue la de antes)
void borrarImg(int n) {
  config.putBool(("i" + String(n) + "on").c_str(), false);
  responder(200, "Imagen borrada. Dejara de verse al reiniciar la placa");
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
  Serial.printf("Subida imagen hueco %d: %u bytes, %s\n",
                slotSubiendo, (unsigned)subidaBytes, subidaBien ? "OK" : "FALLO");
  if (subidaBien) {
    LittleFS.remove(ARCH_IMG[slotSubiendo]);
    if (LittleFS.rename(ARCH_TMP, ARCH_IMG[slotSubiendo])) {
      String base = "i" + String(slotSubiendo);
      config.putInt((base + "w").c_str(), constrain((int)servidor.arg("w").toInt(), 0, 320));
      config.putInt((base + "h").c_str(), constrain((int)servidor.arg("h").toInt(), 0, 170));
      config.putString((base + "t").c_str(), tipoSubida);
      config.putBool((base + "on").c_str(), true);
      responder(200, "Imagen guardada. Se vera al reiniciar la placa");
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

  // Imagenes del login: ver, subir y borrar cada hueco
  for (int n = 0; n < 3; n++) {
    servidor.on(("/img" + String(n)).c_str(), [n]() { enviarImg(n); });
    servidor.on(("/borrarimg" + String(n)).c_str(), [n]() { borrarImg(n); });
    servidor.on(("/subirimg" + String(n)).c_str(), HTTP_POST,
                []() { terminarSubida(); },
                [n]() { slotSubiendo = n; recibirSubida(); });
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
  for (int n = 0; n < 3; n++) {
    String base = "i" + String(n);
    bool encendida = config.getBool((base + "on").c_str(), false);
    if (encendida && LittleFS.exists(ARCH_IMG[n])) {
      imgActiva[n] = true;
      imgW[n] = config.getInt((base + "w").c_str(), 0);
      imgH[n] = config.getInt((base + "h").c_str(), 0);
    } else {
      imgActiva[n] = false;
      if (!encendida) LittleFS.remove(ARCH_IMG[n]);  // limpia una imagen borrada
    }
  }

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
