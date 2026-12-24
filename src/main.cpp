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

const char* WIFI_DEFECTO = "ESP32X";
const char* USUARIO_OK = "xander";
const char* CLAVE_OK = "2200";
const char* CLAVE_SECRETOS = "0022";
const int MAX_SECRETOS = 20;  // cuantos logins fallidos recuerda la placa

Preferences config;  // guarda el nombre del WiFi y los logins fallidos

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
    if (cara.haciendoGesto() || modo == MODO_CARA) cara.dibujar();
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
  .card { width: 100%; max-width: 360px; background: #171f2b; border: 1px solid #263244; border-radius: 18px; padding: 28px 22px; }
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
  /* Solo en la pagina de login (body.reg): fondo azul claro y cabecera */
  #regHeader { display: none; }
  body.reg { background: #cfe8ff; }
  body.reg #regHeader { display: block; background: #0cc; color: #012; text-align: center; font-weight: bold; font-size: 20px; padding: 16px; margin: -16px -16px 24px; }
</style>
</head>
<body class="reg">
  <header id="regHeader">Registro de usuario</header>
  <div id="login">
    <div class="loginTitulo">
      <div class="tituloGrande">ESP32 PRUEBAS</div>
      <div class="subtitulo">welcome</div>
    </div>
    <div class="card">
      <label>Usuario <input id="u" autocomplete="off"></label>
      <label>Contraseña <input id="p" type="password" autocomplete="off" onkeydown="if(event.key==='Enter')entrar()"></label>
      <button onclick="entrar()">Entrar</button>
      <p id="loginError"></p>
    </div>
  </div>

  <div id="config" hidden>
    <h1>ESP32</h1>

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

    <h2>Nombre del WiFi</h2>
    <p style="color:#93a4ba;font-size:14px;margin:0 0 8px">Se aplica al reiniciar la placa.</p>
    <input id="wifi" maxlength="31" placeholder="Nombre del WiFi">
    <button onclick="enviarWifi()" style="margin-top:8px">Guardar nombre</button>

    <h2>Secretos</h2>
    <button onclick="verSecretos()">Ver logins fallidos</button>
    <pre id="secretos" hidden></pre>
  </div>

  <p id="estado">Listo</p>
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
  function entrar(){
    el('loginError').textContent='';
    return fetch('/login?'+new URLSearchParams({user:el('u').value,pass:el('p').value}))
      .then(r=>{if(!r.ok)throw 0;document.body.classList.remove('reg');el('login').hidden=true;el('config').hidden=false;el('p').value='';decir('Listo');})
      .catch(()=>el('loginError').textContent='Usuario o clave incorrectos');
  }
  function verSecretos(){
    var c=prompt('Clave de secretos:');
    if(c===null)return;
    return fetch('/secretos?clave='+encodeURIComponent(c))
      .then(r=>{if(!r.ok)throw 0;return r.text();})
      .then(t=>{var s=el('secretos');s.hidden=false;s.textContent=t;})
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

void enviarPagina() {
  servidor.send_P(200, "text/html; charset=utf-8", PAGINA);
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
  responder(200, "Nombre guardado. Se aplica al reiniciar la placa");
}

String limpiarDato(String v) {
  v = v.substring(0, 40);
  v.replace('\n', ' ');
  v.replace('\r', ' ');
  v.replace('\t', ' ');
  return v;
}

// El login solo es valido con xander / 2200. Los fallos se guardan en secretos.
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
  servidor.on("/cara", recibirCara);
  servidor.on("/pulsar", recibirPulsar);
  servidor.on("/pantalla", recibirPantalla);
  servidor.on("/texto", recibirTexto);
  servidor.on("/wifi", recibirWifi);
  servidor.on("/secretos", verSecretos);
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
