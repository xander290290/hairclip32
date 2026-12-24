#include "Lumi.h"

namespace {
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
}

Lumi::Lumi(Adafruit_GFX& lienzo, const LumiColores& colores)
  : _lienzo(lienzo), _c(colores) {}

void Lumi::begin() {
  _memoria.begin("lumi");
  _record = _memoria.getInt("record", 0);
}

void Lumi::reiniciar() {
  _estado = ESPERA;
  _lumiY = 75;
}

void Lumi::prepararBambu(Bambu& bambu, float x) {
  bambu.x = x;
  bambu.centro = random(46, 113);
  bambu.hueco = max(HUECO_MINIMO, HUECO_INICIAL - _puntos);
  bambu.pasado = false;
}

void Lumi::volar() {
  if (_estado == FIN && millis() - _fin < 600) return;  // evita empezar sin querer

  if (_estado != VOLANDO) {
    _puntos = 0;
    _lumiY = 75;
    for (int i = 0; i < 3; i++) {
      prepararBambu(_bambus[i], _lienzo.width() + 20 + i * BAMBU_SEPARACION);
    }
    _estado = VOLANDO;
  }
  _velocidad = -IMPULSO;
}

void Lumi::perder() {
  _estado = FIN;
  _fin = millis();
  if (_puntos > _record) {
    _record = _puntos;
    _memoria.putInt("record", _record);
  }
}

void Lumi::mover() {
  // Segundos desde el fotograma anterior, para ir igual de rapido siempre
  float segundos = min((millis() - _tiempo) / 1000.0f, 0.05f);
  _tiempo = millis();
  if (_estado != VOLANDO) return;

  _velocidad += GRAVEDAD * segundos;
  _lumiY += _velocidad * segundos;
  if (_lumiY < 8) {  // techo
    _lumiY = 8;
    _velocidad = 0;
  }
  bool choque = _lumiY + 6 >= SUELO_Y;

  float avance = min(VELOCIDAD_MAXIMA, VELOCIDAD_INICIAL + _puntos * 2) * segundos;
  for (Bambu& bambu : _bambus) {
    bambu.x -= avance;
    if (bambu.x < -40) prepararBambu(bambu, bambu.x + 3 * BAMBU_SEPARACION);

    bool encima = LUMI_X + 9 > bambu.x && LUMI_X - 8 < bambu.x + BAMBU_ANCHO;
    bool dentro = _lumiY - 5 > bambu.centro - bambu.hueco / 2 && _lumiY + 5 < bambu.centro + bambu.hueco / 2;
    if (encima && !dentro) choque = true;
    if (!bambu.pasado && bambu.x + BAMBU_ANCHO < LUMI_X - 8) {
      bambu.pasado = true;
      _puntos++;
    }
  }
  if (choque) perder();
}

// ----- Dibujos -----

void Lumi::dibujarNoche() {
  _lienzo.fillScreen(_c.noche);
  for (int i = 0; i < 24; i += 1) {
    _lienzo.fillRect(i * 53 % 320, i * 37 % 130, 2, 2, _c.estrellas);
  }
  _lienzo.fillCircle(270, 32, 17, _c.luna);
  _lienzo.fillCircle(262, 27, 14, _c.noche);  // muerde la luna
}

void Lumi::dibujarSuelo() {
  _lienzo.fillRect(0, SUELO_Y, 320, 12, _c.bambuNudo);
  _lienzo.fillRect(0, SUELO_Y, 320, 2, _c.bambu);
}

// Una cana desde arriba y otra desde abajo, con el hueco en medio
void Lumi::dibujarBambu(int x, int arriba, int abajo) {
  _lienzo.fillRect(x, 0, BAMBU_ANCHO, arriba, _c.bambu);
  _lienzo.fillRect(x + 4, 0, 4, arriba, _c.bambuClaro);
  for (int y = 10; y < arriba; y += 24) {
    _lienzo.fillRect(x - 1, y, BAMBU_ANCHO + 2, 3, _c.bambuNudo);
  }
  _lienzo.fillRect(x, abajo, BAMBU_ANCHO, SUELO_Y - abajo, _c.bambu);
  _lienzo.fillRect(x + 4, abajo, 4, SUELO_Y - abajo, _c.bambuClaro);
  for (int y = abajo + 14; y < SUELO_Y; y += 24) {
    _lienzo.fillRect(x - 1, y, BAMBU_ANCHO + 2, 3, _c.bambuNudo);
  }
  // Hojas
  _lienzo.fillTriangle(x + 22, abajo + 18, x + 22, abajo + 24, x + 36, abajo + 14, _c.bambuClaro);
  _lienzo.fillTriangle(x, arriba - 24, x, arriba - 18, x - 14, arriba - 14, _c.bambuClaro);
}

void Lumi::dibujarLumi(int x, int y, int ala) {
  _lienzo.fillCircle(x - 6, y + 2, 11, _c.brillo);  // resplandor
  _lienzo.fillCircle(x - 6, y + 2, 6, _c.luz);  // luz de la cola
  _lienzo.fillRoundRect(x - 5, y - 4, 13, 9, 4, _c.cuerpo);  // cuerpo
  _lienzo.fillCircle(x + 7, y - 1, 5, _c.cabeza);  // cabeza
  _lienzo.fillRect(x + 8, y - 3, 2, 3, _c.negro);  // ojo
  _lienzo.fillTriangle(x - 3, y - 3, x + 4, y - 3, x - 6, y - 4 - ala, _c.ala);
}

void Lumi::escribirCentrado(const String& texto, int y, int tamano, uint16_t color) {
  _lienzo.setTextSize(tamano);
  _lienzo.setTextColor(color);
  _lienzo.setCursor((_lienzo.width() - (int)texto.length() * 6 * tamano) / 2, y);
  _lienzo.print(texto);
}

void Lumi::dibujar() {
  mover();
  dibujarNoche();
  if (_estado != ESPERA) {
    for (Bambu& bambu : _bambus) {
      dibujarBambu(int(bambu.x), bambu.centro - bambu.hueco / 2, bambu.centro + bambu.hueco / 2);
    }
  }
  dibujarSuelo();
  dibujarLumi(LUMI_X, int(_lumiY), (millis() / 90) % 2 == 0 ? 10 : 3);

  if (_estado == ESPERA) {
    escribirCentrado("LUMI", 28, 5, _c.luz);
    escribirCentrado("Pulsa para volar", 100, 2, _c.blanco);
    escribirCentrado("Record: " + String(_record), 126, 2, _c.ala);
  } else if (_estado == VOLANDO) {
    escribirCentrado(String(_puntos), 6, 3, _c.blanco);
  } else {
    _lienzo.fillRoundRect(50, 32, 220, 106, 10, _c.negro);
    escribirCentrado("Puntos: " + String(_puntos), 44, 3, _c.luz);
    escribirCentrado("Record: " + String(_record), 80, 2, _c.blanco);
    escribirCentrado("Pulsa para repetir", 112, 2, _c.ala);
  }
}
