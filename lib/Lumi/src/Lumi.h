// Minijuego: Lumi, una luciernaga que vuela entre canas de bambu
// Pensado para una pantalla de 320x170. Dibuja en el lienzo que se le pase;
// enviarlo a la pantalla es cosa de quien lo usa.
#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Preferences.h>

// Colores que usa el juego: en un lienzo con paleta (GFXcanvas8) son las
// posiciones de cada color en la paleta; en uno normal, colores RGB565
struct LumiColores {
  uint16_t negro, blanco;
  uint16_t noche, luna, estrellas;              // cielo
  uint16_t bambu, bambuClaro, bambuNudo;        // canas y suelo
  uint16_t brillo, luz, cuerpo, cabeza, ala;    // Lumi
};

class Lumi {
public:
  Lumi(Adafruit_GFX& lienzo, const LumiColores& colores);

  void begin();      // lee el record guardado
  void reiniciar();  // vuelve a la pantalla de inicio
  void volar();      // cada pulsacion: empieza a jugar o sube un poco
  void dibujar();    // mueve el juego y pinta un fotograma en el lienzo

  int puntos() const { return _puntos; }
  int record() const { return _record; }

private:
  enum Estado { ESPERA, VOLANDO, FIN };
  struct Bambu {
    float x;
    int centro;   // altura del centro del hueco
    int hueco;    // tamano del hueco
    bool pasado;  // ya ha dado su punto
  };

  void prepararBambu(Bambu& bambu, float x);
  void perder();
  void mover();
  void dibujarNoche();
  void dibujarSuelo();
  void dibujarBambu(int x, int arriba, int abajo);
  void dibujarLumi(int x, int y, int ala);
  void escribirCentrado(const String& texto, int y, int tamano, uint16_t color);

  Adafruit_GFX& _lienzo;
  LumiColores _c;
  Preferences _memoria;  // guarda el record aunque se apague la placa

  int _estado = ESPERA;
  Bambu _bambus[3];
  float _lumiY = 75;
  float _velocidad = 0;  // positiva = cae
  int _puntos = 0;
  int _record = 0;
  unsigned long _tiempo = 0;  // ultimo fotograma
  unsigned long _fin = 0;
};
