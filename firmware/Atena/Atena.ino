#include <Wire.h>
#include <RTClib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include <esp_random.h>

#include <vector>

#include "AtenaBattery.h"
#include "AtenaStorage.h"
#include "AtenaSync.h"
#include "AtenaReviewClock.h"
#include "AtenaUi.h"

constexpr int TFT_DC = 16;
constexpr int TFT_RST = 17;
constexpr int ANCHO = 240;
constexpr int ALTO = 240;
constexpr int BARRA_Y = 5;
constexpr int BARRA_ALTO = 21;
constexpr int CUERPO_Y = 33;
constexpr int PIE_Y = 214;

constexpr int PIN_BATERIA = 35;
constexpr int FACTOR_DIVISOR = 3;
constexpr int PIN_CARGANDO = 32;
constexpr int PIN_CARGA_COMPLETA = 33;

constexpr int PIN_BTN[] = {25, 26, 27};
bool lecturaBtn[] = {HIGH, HIGH, HIGH};
bool estadoBtn[] = {HIGH, HIGH, HIGH};
uint32_t tBtn[] = {0, 0, 0};

constexpr int OJOS_Y = 110;
constexpr int OJOS_H = 100;
constexpr int LIENZO_W = 184;
constexpr int LIENZO_H = 130;
constexpr int LIENZO_X = (ANCHO - LIENZO_W) / 2;
constexpr int ANCHO_OJO = 56;
constexpr int ALTO_OJO = 70;
constexpr int RADIO_OJO = 16;
constexpr int OJO_IZQ_X = 52;
constexpr int OJO_DER_X = 132;
constexpr uint16_t COLOR_OJO = AtenaUi::accent;
constexpr int DURACION_PARPADEO = 220;

Adafruit_ST7789 tft(-1, TFT_DC, TFT_RST);
GFXcanvas16 lienzo(LIENZO_W, LIENZO_H);
GFXcanvas16 barra(ANCHO, BARRA_ALTO);
RTC_DS3231 rtc;
AtenaStorage storage;
AtenaSync sincronizador(storage);

enum class Pantalla {
  Inicio, Menu, Pregunta, Respuesta, Valorar, Sincronizar, Vincular, Mensaje,
  Pomodoros, PomodoroActivo, PomodoroFinal, Agenda, AvisoRepaso, RepasoActivo, RepasoFinal
};
Pantalla pantalla = Pantalla::Inicio;
Pantalla regreso = Pantalla::Menu;
int seleccion = 0;
uint16_t tarjeta = 0;
size_t pagina = 0;
std::vector<uint32_t> offsetsPagina;
AtenaStorage::Page textoPagina;
const char* mensaje = "";
PomodoroTimer temporizador;
PomodoroTimer::Frame cuadroPomodoro{};
size_t pomodoroElegido = 0;
size_t repasoElegido = 0;
size_t repasoActivo = 0;
uint32_t utcAgenda = 0;
uint32_t inicioRepaso = 0;
uint32_t confirmacionRepasoUtc = 0;
uint32_t segundosRepaso = 0;
bool resultadoGuardado = false;
bool avisoVisible = false;
uint32_t venceAviso = 0;
char avisoAgenda[195] = {};
uint8_t avisosPendientes[AtenaAgenda::maxSessions] = {};
bool rtcDisponible = false;
bool relojConfiable = false;
int ultimoSegundo = -2;
AtenaBattery bateria;
int milivoltiosAdcBateria = 0;
int ultimoPorcentajeMostrado = -2;
bool ultimaCargaMostrada = false;
bool ultimoWifiMostrado = false;
float miraX = 0, miraY = 0;
float destinoX = 0, destinoY = 0;
float altoOjo = ALTO_OJO;
bool parpadeando = false;
bool feliz = false;
uint32_t tInicioParpadeo = 0;
uint32_t tSiguienteParpadeo = 2000;
uint32_t tSiguienteMirada = 1500;
uint32_t tUltimoFrame = 0;
uint32_t tUltimaLectura = 0;
uint32_t tUltimaBateria = 0;
uint32_t tFinFeliz = 0;

bool vencido(uint32_t ahora, uint32_t limite) {
  return static_cast<int32_t>(ahora - limite) >= 0;
}

void leerBateria() {
  constexpr int muestras = 20;
  int suma = 0;
  for (int i = 0; i < muestras; ++i) {
    suma += analogReadMilliVolts(PIN_BATERIA);
  }
  milivoltiosAdcBateria = (suma + muestras / 2) / muestras;
  const auto estado = digitalRead(PIN_CARGANDO) == LOW ? AtenaBattery::Charge::Charging
      : digitalRead(PIN_CARGA_COMPLETA) == LOW ? AtenaBattery::Charge::Full : AtenaBattery::Charge::Idle;
  bateria.update(milivoltiosAdcBateria * FACTOR_DIVISOR, estado);
}

time_t horaUtc() {
  if (!rtcDisponible || !relojConfiable || rtc.lostPower()) return 0;
  const DateTime local = rtc.now();
  if (!local.isValid() || local.year() < 2024) return 0;
  return static_cast<time_t>(local.unixtime()) - sincronizador.timezoneOffset() * 60;
}

bool fechaDeEstudio(char (&iso)[25]) {
  const time_t utc = horaUtc();
  tm date{};
  return utc && gmtime_r(&utc, &date) && strftime(iso, sizeof(iso), "%Y-%m-%dT%H:%M:%SZ", &date);
}

void actualizarBarraSuperior() {
  const DateTime ahoraRTC = rtcDisponible ? rtc.now() : DateTime(2000, 1, 1);
  const bool fechaValida = relojConfiable && ahoraRTC.isValid() && ahoraRTC.year() >= 2024;
  const int segundo = fechaValida ? ahoraRTC.second() : -1;
  const bool hayCarga = bateria.charging();
  const bool hayWifi = sincronizador.isWiFiConnected();
  const int porcentajeBateria = bateria.percent();
  if (segundo == ultimoSegundo && porcentajeBateria == ultimoPorcentajeMostrado &&
      hayCarga == ultimaCargaMostrada && hayWifi == ultimoWifiMostrado) return;
  ultimoSegundo = segundo;
  ultimoPorcentajeMostrado = porcentajeBateria;
  ultimaCargaMostrada = hayCarga;
  ultimoWifiMostrado = hayWifi;

  char fecha[9] = "--/--/--";
  char hora[9] = "--:--:--";
  char porcentaje[5] = "--%";
  if (fechaValida) {
    snprintf(fecha, sizeof(fecha), "%02d/%02d/%02d", ahoraRTC.day(), ahoraRTC.month(), ahoraRTC.year() % 100);
    snprintf(hora, sizeof(hora), "%02d:%02d:%02d", ahoraRTC.hour(), ahoraRTC.minute(), segundo);
  }
  if (porcentajeBateria >= 0) snprintf(porcentaje, sizeof(porcentaje), "%d%%", porcentajeBateria);

  barra.fillScreen(AtenaUi::background);
  AtenaUi::wifi(barra, 21, 14, hayWifi);
  AtenaUi::text(barra, fecha, 39, 5, 52, 1, AtenaUi::secondary);
  AtenaUi::text(barra, hora, 89, 2, 76, 2, AtenaUi::foreground, 1, true);
  AtenaUi::text(barra, porcentaje, 199, 5, 33, 1, AtenaUi::foreground, 1, true);

  constexpr int cuerpoAncho = 24;
  constexpr int cuerpoAlto = 13;
  constexpr int terminalAncho = 2;
  constexpr int bateriaY = 4;
  constexpr int bateriaX = 171;
  barra.drawRoundRect(bateriaX, bateriaY, cuerpoAncho, cuerpoAlto, 2, AtenaUi::foreground);
  barra.fillRect(bateriaX + cuerpoAncho, bateriaY + 4, terminalAncho, 5, AtenaUi::foreground);
  if (porcentajeBateria >= 0) {
    const uint16_t color = porcentajeBateria <= 20 ? ST77XX_RED :
                           porcentajeBateria <= 50 ? AtenaUi::warning : AtenaUi::accent;
    const int ancho = (porcentajeBateria * (cuerpoAncho - 4) + 50) / 100;
    if (ancho) barra.fillRect(bateriaX + 2, bateriaY + 2, ancho, cuerpoAlto - 4, color);
  }
  if (hayCarga) {
    barra.drawLine(bateriaX + 13, bateriaY + 2, bateriaX + 10, bateriaY + 6, AtenaUi::warning);
    barra.drawFastHLine(bateriaX + 10, bateriaY + 6, 5, AtenaUi::warning);
    barra.drawLine(bateriaX + 14, bateriaY + 6, bateriaX + 11, bateriaY + 10, AtenaUi::warning);
  }

  tft.drawRGBBitmap(0, BARRA_Y, barra.getBuffer(), ANCHO, BARRA_ALTO);
  tft.drawFastHLine(12, 29, ANCHO - 24, AtenaUi::border);
}

void actualizarAnimacion(uint32_t ahora) {
  if (vencido(ahora, tSiguienteMirada)) {
    if (random(3) == 0) {
      destinoX = 0;
      destinoY = 0;
    } else {
      destinoX = random(-18, 19);
      destinoY = random(-8, 9);
    }
    tSiguienteMirada = ahora + random(1500, 4000);
  }
  constexpr float velocidad = 0.25f;
  miraX += (destinoX - miraX) * velocidad;
  miraY += (destinoY - miraY) * velocidad;

  if (!parpadeando && vencido(ahora, tSiguienteParpadeo)) {
    parpadeando = true;
    tInicioParpadeo = ahora;
  }
  if (parpadeando) {
    const uint32_t transcurrido = ahora - tInicioParpadeo;
    const uint32_t movimiento = DURACION_PARPADEO / 2;
    if (transcurrido >= DURACION_PARPADEO) {
      parpadeando = false;
      altoOjo = ALTO_OJO;
      tSiguienteParpadeo = ahora + random(2000, 5000);
    } else {
      const float k = min(transcurrido, DURACION_PARPADEO - transcurrido) / static_cast<float>(movimiento);
      altoOjo = ALTO_OJO - k * (ALTO_OJO - 6);
    }
  }
}

void dibujarOjos() {
  lienzo.fillScreen(AtenaUi::background);
  const int centros[] = {OJO_IZQ_X, OJO_DER_X};

  for (const int centro : centros) {
    if (feliz) {
      const int cx = centro + static_cast<int>(miraX);
      const int cy = OJOS_H / 2 + 6;
      lienzo.fillCircle(cx, cy, 28, COLOR_OJO);
      lienzo.fillCircle(cx, cy + 16, 28, AtenaUi::background);
    } else {
      const int h = static_cast<int>(altoOjo);
      const int x = centro + static_cast<int>(miraX) - ANCHO_OJO / 2;
      const int y = OJOS_H / 2 + static_cast<int>(miraY) - h / 2;
      lienzo.fillRoundRect(x, y, ANCHO_OJO, h, min(RADIO_OJO, h / 2), COLOR_OJO);
      if (h > 30) lienzo.fillCircle(x + 16, y + 18, 7, AtenaUi::foreground);
    }
  }
  tft.drawRGBBitmap(LIENZO_X, OJOS_Y, lienzo.getBuffer(), LIENZO_W, OJOS_H);
}

void texto(const char* value, int y, int scale = 2, uint16_t color = AtenaUi::foreground, int maxRows = 1) {
  AtenaUi::text(tft, value, 12, y, ANCHO - 24, scale, color, maxRows);
}

void ayuda(const char* value) {
  AtenaUi::card(tft, 12, 213, ANCHO - 24, 22);
  AtenaUi::text(tft, value, 16, 218, ANCHO - 32, 1, AtenaUi::secondary, 1, true, AtenaUi::surface);
}

void opciones(const char* const* lista, int count) {
  const int height = count == 5 ? 25 : 34;
  const int start = count == 5 ? 61 : 72;
  for (int i = 0; i < count; ++i) {
    AtenaUi::button(tft, lista[i], 12, start + i * (height + 5), ANCHO - 24, height, i == seleccion);
  }
  ayuda("< / > elegir   Enter confirmar");
}

int64_t diaLocal(uint32_t utc) {
  return reviewLocalDay(utc, sincronizador.timezoneOffset());
}

bool repasoDisponible(size_t index, uint32_t utc) {
  const auto& agenda = sincronizador.agenda();
  const auto& entry = agenda.get(index);
  return !entry.result && reviewAvailable(utc, entry.start, agenda.expiresAt(index), sincronizador.timezoneOffset());
}

bool enAgenda(size_t index) {
  return repasoDisponible(index, utcAgenda) && diaLocal(sincronizador.agenda().get(index).start) <= diaLocal(utcAgenda);
}

size_t indiceAgenda(size_t position) {
  const auto& agenda = sincronizador.agenda();
  for (size_t i = 0; i < agenda.size(); ++i) {
    if (enAgenda(i) && position-- == 0) return i;
  }
  return agenda.size();
}

size_t cantidadAgenda() {
  const auto& agenda = sincronizador.agenda();
  size_t count = 0;
  for (size_t i = 0; i < agenda.size(); ++i) if (enAgenda(i)) ++count;
  return count;
}

size_t siguienteAgenda() {
  const auto& agenda = sincronizador.agenda();
  size_t position = 0;
  for (size_t i = 0; i < agenda.size(); ++i) {
    const auto& entry = agenda.get(i);
    if (!enAgenda(i)) continue;
    if (entry.start >= utcAgenda) return position;
    ++position;
  }
  return 0;
}

void horaDeRepaso(uint32_t utc, char* output, size_t capacity) {
  const time_t local = static_cast<time_t>(utc) + sincronizador.timezoneOffset() * 60;
  tm date{};
  gmtime_r(&local, &date);
  strftime(output, capacity, "%H:%M", &date);
}

void dibujarAgendaInicio() {
  tft.fillRect(0, CUERPO_Y, ANCHO, OJOS_Y - CUERPO_Y, AtenaUi::background);
  texto("Atena", 36, 2, AtenaUi::accent);
  AtenaUi::card(tft, 12, 61, ANCHO - 24, 43);
  const auto& agenda = sincronizador.agenda();
  const size_t index = indiceAgenda(siguienteAgenda());
  if (index >= agenda.size()) {
    AtenaUi::text(tft, utcAgenda ? "Sin repasos para hoy" : "Configura el reloj por USB",
                  20, 77, 200, 1, AtenaUi::secondary, 1, true, AtenaUi::surface);
    return;
  }
  const auto& entry = agenda.get(index);
  char clock[6], line[34];
  horaDeRepaso(entry.start, clock, sizeof(clock));
  snprintf(line, sizeof(line), "%s  %s", entry.start >= utcAgenda ? "Próximo repaso" : "Repaso pendiente", clock);
  AtenaUi::text(tft, line, 21, 66, 198, 1, AtenaUi::accent, 1, false, AtenaUi::surface);
  AtenaUi::text(tft, entry.topic, 21, 78, 198, 1, AtenaUi::foreground, 2, false, AtenaUi::surface);
}

void dibujarAvisoBreve() {
  tft.fillRect(0, 210, ANCHO, 30, AtenaUi::background);
  AtenaUi::card(tft, 12, 210, ANCHO - 24, 29, AtenaUi::accentSurface, AtenaUi::accent);
  AtenaUi::text(tft, avisoAgenda, 21, 213, 198, 1, AtenaUi::foreground, 2, false, AtenaUi::accentSurface);
}

void dibujarTemporizador(uint64_t segundos, uint64_t total, uint16_t color) {
  AtenaUi::timer(lienzo, segundos, total, color);
  tft.drawRGBBitmap(LIENZO_X, 79, lienzo.getBuffer(), LIENZO_W, LIENZO_H);
}

void dibujarTiempoRepaso() {
  const auto& entry = sincronizador.agenda().get(repasoActivo);
  dibujarTemporizador(segundosRepaso, uint64_t{entry.minutes} * 60, AtenaUi::accent);
}

void dibujarTiempoPomodoro() {
  const auto minutos = sincronizador.pomodoro(pomodoroElegido);
  const bool descanso = cuadroPomodoro.phase == PomodoroTimer::Phase::Rest;
  dibujarTemporizador(cuadroPomodoro.remainingSeconds, uint64_t{descanso ? minutos.rest : minutos.work} * 60,
                      descanso ? AtenaUi::rest : AtenaUi::accent);
}

void dibujarPantalla() {
  tft.fillRect(0, CUERPO_Y, ANCHO, ALTO - CUERPO_Y, AtenaUi::background);
  char encabezado[40];
  switch (pantalla) {
    case Pantalla::Inicio:
      dibujarOjos();
      dibujarAgendaInicio();
      ayuda("Enter para abrir el menú");
      break;
    case Pantalla::Menu: {
      const char* lista[] = {"Flashcards", "Pomodoros", "Agenda", "Sincronizar", "Volver"};
      texto("Menú", 36, 2, AtenaUi::accent);
      opciones(lista, 5);
      break;
    }
    case Pantalla::Agenda: {
      texto("Agenda de repasos", 36, 2, AtenaUi::accent);
      const auto& agenda = sincronizador.agenda();
      const size_t index = indiceAgenda(repasoElegido);
      if (index >= agenda.size()) {
        AtenaUi::card(tft, 12, 65, 216, 94);
        AtenaUi::text(tft, !utcAgenda ? "Ajusta el reloj\npor USB" :
                      repasoElegido == 0 ? "Sin repasos\npara hoy" : "Volver al menú",
                      20, 85, 200, 2, AtenaUi::foreground, 2, true, AtenaUi::surface);
        ayuda(repasoElegido ? "< / > elegir   Enter volver" : "Enter para volver");
      } else {
        const auto& entry = agenda.get(index);
        char clock[6];
        horaDeRepaso(entry.start, clock, sizeof(clock));
        AtenaUi::card(tft, 12, 65, 216, 123);
        snprintf(encabezado, sizeof(encabezado), "Repaso %u de %u", static_cast<unsigned>(repasoElegido + 1),
                 static_cast<unsigned>(cantidadAgenda()));
        AtenaUi::text(tft, encabezado, 22, 74, 196, 1, AtenaUi::secondary, 1, false, AtenaUi::surface);
        AtenaUi::text(tft, entry.topic, 22, 91, 196, 2, AtenaUi::foreground, 3, false, AtenaUi::surface);
        snprintf(encabezado, sizeof(encabezado), "%s  /  %u min", clock, entry.minutes);
        AtenaUi::text(tft, encabezado, 22, 158, 196, 1, AtenaUi::accent, 1, false, AtenaUi::surface);
        const bool pendiente = entry.start <= utcAgenda;
        AtenaUi::text(tft, pendiente ? "Pendiente" : "Programado para hoy", 22, 171, 196, 1,
                      pendiente ? AtenaUi::warning : AtenaUi::secondary, 1, false, AtenaUi::surface);
        ayuda(pendiente ? "< / > elegir   Enter abrir" : "< / > elegir");
      }
      break;
    }
    case Pantalla::AvisoRepaso: {
      const auto& entry = sincronizador.agenda().get(repasoActivo);
      AtenaUi::text(tft, "Hora de repasar", 12, 36, 216, 2, AtenaUi::accent, 1, true);
      for (const int x : {80, 126}) {
        tft.fillRoundRect(x, 65, 34, 30, 14, AtenaUi::foreground);
        tft.fillCircle(x + 18, 84, 7, AtenaUi::background);
      }
      AtenaUi::text(tft, entry.topic, 12, 101, 216, 2, AtenaUi::foreground, 2, true);
      snprintf(encabezado, sizeof(encabezado), "%u min", entry.minutes);
      AtenaUi::text(tft, encabezado, 12, 146, 216, 1, AtenaUi::secondary, 1, true);
      AtenaUi::button(tft, "Iniciar", 12, 169, 104, 34, seleccion == 0);
      AtenaUi::button(tft, "Omitir", 124, 169, 104, 34, seleccion == 1);
      ayuda("< / > elegir   Enter confirmar");
      break;
    }
    case Pantalla::RepasoActivo:
      AtenaUi::text(tft, "Repasando", 12, 37, 216, 2, AtenaUi::accent, 1, true);
      AtenaUi::text(tft, sincronizador.agenda().get(repasoActivo).topic, 12, 55, 216, 1,
                    AtenaUi::foreground, 2, true);
      dibujarTiempoRepaso();
      break;
    case Pantalla::RepasoFinal:
      texto("Repaso finalizado", 36, 2, AtenaUi::accent);
      AtenaUi::card(tft, 12, 70, 216, 71);
      AtenaUi::text(tft, resultadoGuardado ? "Resultado\nguardado" : "No se guardó\nel resultado", 20, 84, 200, 2,
                    resultadoGuardado ? AtenaUi::accent : AtenaUi::warning, 2, true, AtenaUi::surface);
      ayuda(resultadoGuardado ? "Enter para volver al inicio" : "Enter para reintentar");
      break;
    case Pantalla::Pomodoros: {
      texto("Pomodoros", 36, 2, AtenaUi::accent);
      const size_t total = sincronizador.pomodoroCount();
      if (total == 0) {
        AtenaUi::card(tft, 12, 65, 216, 94);
        AtenaUi::text(tft, "Crea un Pomodoro\nen la web y\nsincroniza", 20, 78, 200, 2,
                      AtenaUi::foreground, 3, true, AtenaUi::surface);
        ayuda("Enter para volver");
      } else if (pomodoroElegido == total) {
        AtenaUi::button(tft, "Volver al menú", 12, 72, 216, 34, true);
        ayuda("< / > elegir   Enter volver");
      } else {
        const auto minutos = sincronizador.pomodoro(pomodoroElegido);
        snprintf(encabezado, sizeof(encabezado), "%u / %u", static_cast<unsigned>(pomodoroElegido + 1),
                 static_cast<unsigned>(total));
        texto(encabezado, 62, 1, AtenaUi::secondary);
        AtenaUi::card(tft, 12, 83, 216, 45);
        AtenaUi::card(tft, 12, 137, 216, 45);
        AtenaUi::text(tft, "Trabajo", 22, 96, 100, 2, AtenaUi::accent, 1, false, AtenaUi::surface);
        snprintf(encabezado, sizeof(encabezado), "%lu min", static_cast<unsigned long>(minutos.work));
        AtenaUi::text(tft, encabezado, 124, 100, 96, 1, AtenaUi::foreground, 1, true, AtenaUi::surface);
        AtenaUi::text(tft, "Descanso", 22, 150, 100, 2, AtenaUi::rest, 1, false, AtenaUi::surface);
        snprintf(encabezado, sizeof(encabezado), "%lu min", static_cast<unsigned long>(minutos.rest));
        AtenaUi::text(tft, encabezado, 124, 154, 96, 1, AtenaUi::foreground, 1, true, AtenaUi::surface);
        ayuda("< / > elegir   Enter iniciar");
      }
      break;
    }
    case Pantalla::PomodoroActivo: {
      if (cuadroPomodoro.phase != PomodoroTimer::Phase::Alert) {
        const bool descanso = cuadroPomodoro.phase == PomodoroTimer::Phase::Rest;
        AtenaUi::text(tft, descanso ? "Descanso" : "Concentración", 12, 37, 216, 2,
                      descanso ? AtenaUi::rest : AtenaUi::accent, 1, true);
        dibujarTiempoPomodoro();
        if (cuadroPomodoro.greeting) ayuda("¡Vamos a concentrarnos!");
      }
      break;
    }
    case Pantalla::PomodoroFinal: {
      const char* lista[] = {"Repetir Pomodoro", "Salir"};
      texto("Pomodoro completo", 36, 2, AtenaUi::accent);
      opciones(lista, 2);
      break;
    }
    case Pantalla::Pregunta:
    case Pantalla::Respuesta:
      snprintf(encabezado, sizeof(encabezado), "%s %u/%u  pág. %u",
               pantalla == Pantalla::Pregunta ? "Pregunta" : "Respuesta", tarjeta + 1,
               storage.current().count, static_cast<unsigned>(pagina + 1));
      texto(encabezado, CUERPO_Y, 1, AtenaUi::accent);
      for (unsigned row = 0; row < AtenaStorage::Page::rows; ++row) {
        AtenaUi::pageRow(tft, textoPagina.characters[row], 12, 49 + row * 20, ANCHO - 24);
      }
      texto(textoPagina.nextOffset ? "< / > página" : "< atrás", PIE_Y, 1, AtenaUi::secondary);
      texto(pantalla == Pantalla::Pregunta ? "Enter: respuesta" : "Enter: valorar", PIE_Y + 13, 1, AtenaUi::secondary);
      break;
    case Pantalla::Valorar: {
      const char* lista[] = {"La recordé", "Repasar", "Volver al mazo"};
      texto("Valorar", 36, 2, AtenaUi::accent);
      opciones(lista, 3);
      break;
    }
    case Pantalla::Vincular:
      texto("Vincular Atena", 36, 2, AtenaUi::accent);
      AtenaUi::card(tft, 12, 70, 216, 53, AtenaUi::accentSurface);
      AtenaUi::text(tft, sincronizador.pairingCode().c_str(), 20, 83, 200, 3, AtenaUi::accent, 1, true,
                    AtenaUi::accentSurface);
      texto("Introduce el código en Dispositivo, en la web.", 135, 1, AtenaUi::foreground, 4);
      ayuda("Enter para cancelar");
      break;
    case Pantalla::Sincronizar:
      texto("Sincronizando...", 36, 2, AtenaUi::accent);
      break;
    case Pantalla::Mensaje:
      texto(mensaje, 48, 2, AtenaUi::foreground, 8);
      ayuda("Enter para volver");
      break;
  }
  if (avisoVisible) dibujarAvisoBreve();
}

void mostrarMensaje(const char* text, Pantalla volver = Pantalla::Menu) {
  mensaje = text;
  regreso = volver;
  pantalla = Pantalla::Mensaje;
  dibujarPantalla();
}

bool cargarPagina() {
  if (!storage.readPage(offsetsPagina[pagina], textoPagina)) {
    mostrarMensaje("No se pudo leer la tarjeta.");
    return false;
  }
  if (textoPagina.nextOffset && offsetsPagina.size() == pagina + 1) offsetsPagina.push_back(textoPagina.nextOffset);
  dibujarPantalla();
  return true;
}

void abrirTexto(bool answer) {
  const uint32_t offset = storage.textOffset(tarjeta, answer);
  if (!offset) {
    mostrarMensaje("Sin mazo. Publica flashcards y sincroniza.");
    return;
  }
  pantalla = answer ? Pantalla::Respuesta : Pantalla::Pregunta;
  pagina = 0;
  offsetsPagina.clear();
  offsetsPagina.push_back(offset);
  cargarPagina();
}

void abrirMenu() {
  pantalla = Pantalla::Menu;
  seleccion = 0;
  dibujarPantalla();
}

void abrirRepaso(size_t index) {
  repasoActivo = index;
  seleccion = 0;
  pantalla = Pantalla::AvisoRepaso;
  avisoVisible = false;
  dibujarPantalla();
}

void actualizarRepaso(uint32_t ahora) {
  const auto& entry = sincronizador.agenda().get(repasoActivo);
  const uint32_t remaining = reviewRemaining(inicioRepaso, ahora, entry.minutes);
  if (remaining == segundosRepaso) return;
  segundosRepaso = remaining;
  if (remaining) {
    dibujarTiempoRepaso();
    return;
  }
  if (!resultadoGuardado) {
    resultadoGuardado = sincronizador.agenda().finish(repasoActivo, AtenaAgenda::Completed, confirmacionRepasoUtc);
  }
  pantalla = Pantalla::RepasoFinal;
  dibujarPantalla();
}

void revisarAvisos(uint32_t ahora) {
  const uint32_t utc = horaUtc();
  if (avisoVisible && vencido(ahora, venceAviso)) {
    avisoVisible = false;
    dibujarPantalla();
  }
  if (utc == utcAgenda) return;
  const uint32_t previous = utcAgenda && utcAgenda < utc ? utcAgenda : utc ? utc - 1 : 0;
  const auto& agenda = sincronizador.agenda();
  bool cambioAgenda = !utcAgenda || !utc || diaLocal(utcAgenda) != diaLocal(utc);
  for (size_t i = 0; !cambioAgenda && i < agenda.size(); ++i) {
    cambioAgenda = repasoDisponible(i, utcAgenda) != repasoDisponible(i, utc);
  }
  utcAgenda = utc;
  if (pantalla == Pantalla::AvisoRepaso && !repasoDisponible(repasoActivo, utc)) {
    pantalla = Pantalla::Inicio;
    dibujarPantalla();
  } else if (cambioAgenda && pantalla == Pantalla::Inicio) {
    dibujarAgendaInicio();
  } else if (cambioAgenda && pantalla == Pantalla::Agenda) {
    repasoElegido = siguienteAgenda();
    dibujarPantalla();
  }
  if (!utc || pantalla == Pantalla::Vincular || pantalla == Pantalla::Sincronizar ||
      pantalla == Pantalla::AvisoRepaso || pantalla == Pantalla::RepasoFinal) return;
  for (size_t i = 0; i < agenda.size(); ++i) {
    const auto& entry = agenda.get(i);
    if (!repasoDisponible(i, utc) || (pantalla == Pantalla::RepasoActivo && i == repasoActivo)) {
      avisosPendientes[i] = 0;
      continue;
    }
    const uint8_t bit = reviewNotice(previous, utc, entry.start, entry.seen).bit;
    if (utc >= entry.start) avisosPendientes[i] = bit;
    else avisosPendientes[i] |= bit;
  }
  if (avisoVisible) return;
  for (size_t i = 0; i < agenda.size(); ++i) {
    const uint8_t bits = avisosPendientes[i];
    if (!bits) continue;
    const auto entry = agenda.get(i);
    uint8_t bit = reviewDue;
    uint8_t minutes = 0;
    if (!(bits & reviewDue)) {
      for (size_t j = 0; j < sizeof(reviewThresholds); ++j) {
        if (!(bits & (1 << j))) continue;
        bit = 1 << j;
        minutes = reviewThresholds[j];
        break;
      }
    }
    if (!sincronizador.agenda().mark(i, bit)) continue;
    avisosPendientes[i] &= ~bit;
    if (bit == reviewDue && (pantalla == Pantalla::Inicio || pantalla == Pantalla::Menu ||
                            pantalla == Pantalla::Agenda || pantalla == Pantalla::Pomodoros)) {
      abrirRepaso(i);
      return;
    }
    if (minutes) snprintf(avisoAgenda, sizeof(avisoAgenda), "En %u min: %s", minutes, entry.topic);
    else snprintf(avisoAgenda, sizeof(avisoAgenda), "%s: %s",
                  utc - entry.start < 60 ? "Ya es hora de repasar" : "Repaso pendiente", entry.topic);
    avisoVisible = true;
    venceAviso = ahora + 4000;
    dibujarAvisoBreve();
    return;
  }
}

void iniciarPomodoro(uint32_t ahora) {
  temporizador.start(sincronizador.pomodoro(pomodoroElegido), ahora);
  cuadroPomodoro = temporizador.update(ahora);
  pantalla = Pantalla::PomodoroActivo;
  dibujarPantalla();
}

void actualizarPomodoro(uint32_t ahora) {
  const auto anterior = cuadroPomodoro;
  cuadroPomodoro = temporizador.update(ahora);
  if (cuadroPomodoro.phase == PomodoroTimer::Phase::Done) {
    seleccion = 0;
    pantalla = Pantalla::PomodoroFinal;
    dibujarPantalla();
    return;
  }

  const bool cambio = anterior.phase != cuadroPomodoro.phase;
  if (cuadroPomodoro.phase == PomodoroTimer::Phase::Alert) {
    const uint8_t previo = anterior.brightness;
    const uint8_t brillo = cuadroPomodoro.brightness;
    const uint16_t color = tft.color565(brillo, brillo, brillo);
    if (cambio || tft.color565(previo, previo, previo) != color) {
      tft.fillRect(0, CUERPO_Y, ANCHO, ALTO - CUERPO_Y, color);
    }
    return;
  }

  if (cambio) dibujarPantalla();
  else {
    if (anterior.greeting && !cuadroPomodoro.greeting && !avisoVisible) {
      tft.fillRect(0, 213, ANCHO, ALTO - 213, AtenaUi::background);
    }
    if (anterior.remainingSeconds != cuadroPomodoro.remainingSeconds) dibujarTiempoPomodoro();
  }
}

void accionBoton(int i, uint32_t ahora) {
  switch (pantalla) {
    case Pantalla::Inicio:
      if (i == 1) abrirMenu();
      else {
        feliz = false;
        destinoX = i == 0 ? -24 : 24;
        destinoY = 0;
        tSiguienteMirada = ahora + 1500;
      }
      break;
    case Pantalla::Menu:
      if (i != 1) {
        seleccion = (seleccion + (i == 0 ? 4 : 1)) % 5;
        dibujarPantalla();
      } else if (seleccion == 0) {
        tarjeta = 0;
        abrirTexto(false);
      } else if (seleccion == 1) {
        pantalla = Pantalla::Pomodoros;
        pomodoroElegido = 0;
        dibujarPantalla();
      } else if (seleccion == 2) {
        utcAgenda = horaUtc();
        repasoElegido = siguienteAgenda();
        pantalla = Pantalla::Agenda;
        dibujarPantalla();
      } else if (seleccion == 3) {
        memset(avisosPendientes, 0, sizeof(avisosPendientes));
        avisoVisible = false;
        pantalla = Pantalla::Sincronizar;
        dibujarPantalla();
        if (const char* resultado = sincronizador.start(horaUtc(), actualizarBarraSuperior)) {
          actualizarBarraSuperior();
          mostrarMensaje(resultado);
        } else {
          pantalla = Pantalla::Vincular;
          dibujarPantalla();
        }
      } else {
        pantalla = Pantalla::Inicio;
        feliz = true;
        tFinFeliz = ahora + 2000;
        dibujarPantalla();
      }
      break;
    case Pantalla::Agenda: {
      const size_t total = cantidadAgenda();
      const size_t index = indiceAgenda(repasoElegido);
      const uint32_t utc = horaUtc();
      if (i != 1) {
        repasoElegido = (repasoElegido + (i == 0 ? total : 1)) % (total + 1);
        dibujarPantalla();
      } else if (index >= sincronizador.agenda().size()) abrirMenu();
      else if (repasoDisponible(index, utc) && sincronizador.agenda().get(index).start <= utc) abrirRepaso(index);
      break;
    }
    case Pantalla::AvisoRepaso: {
      const uint32_t utc = horaUtc();
      if (!repasoDisponible(repasoActivo, utc)) {
        pantalla = Pantalla::Inicio;
        dibujarPantalla();
      } else if (i != 1) {
        seleccion = 1 - seleccion;
        dibujarPantalla();
      } else if (seleccion == 0) {
        const auto& entry = sincronizador.agenda().get(repasoActivo);
        confirmacionRepasoUtc = max(utc, entry.start);
        const auto minutos = entry.minutes;
        resultadoGuardado = sincronizador.agenda().finish(repasoActivo, AtenaAgenda::Completed, confirmacionRepasoUtc);
        inicioRepaso = millis();
        segundosRepaso = minutos * 60;
        pantalla = Pantalla::RepasoActivo;
        dibujarPantalla();
      } else {
        if (!sincronizador.agenda().finish(repasoActivo, AtenaAgenda::Skipped, utc)) {
          mostrarMensaje("No se guardó. Vuelve a intentar.", Pantalla::AvisoRepaso);
        } else {
          pantalla = Pantalla::Inicio;
          dibujarPantalla();
        }
      }
      break;
    }
    case Pantalla::RepasoActivo:
      break;
    case Pantalla::RepasoFinal:
      if (i == 1) {
        if (resultadoGuardado) pantalla = Pantalla::Inicio;
        else resultadoGuardado = sincronizador.agenda().finish(repasoActivo, AtenaAgenda::Completed, confirmacionRepasoUtc);
        dibujarPantalla();
      }
      break;
    case Pantalla::Pomodoros: {
      const size_t total = sincronizador.pomodoroCount();
      if (i == 1) {
        if (!total || pomodoroElegido == total) abrirMenu();
        else iniciarPomodoro(ahora);
      } else if (total) {
        pomodoroElegido = (pomodoroElegido + (i == 0 ? total : 1)) % (total + 1);
        dibujarPantalla();
      }
      break;
    }
    case Pantalla::PomodoroActivo:
      break;
    case Pantalla::PomodoroFinal:
      if (i != 1) {
        seleccion = 1 - seleccion;
        dibujarPantalla();
      } else if (seleccion == 0) iniciarPomodoro(ahora);
      else {
        pantalla = Pantalla::Pomodoros;
        dibujarPantalla();
      }
      break;
    case Pantalla::Pregunta:
    case Pantalla::Respuesta:
      if (i == 0 && pagina > 0) { --pagina; cargarPagina(); }
      else if (i == 0 && pantalla == Pantalla::Respuesta) abrirTexto(false);
      else if (i == 0) abrirMenu();
      else if (i == 2 && textoPagina.nextOffset) { ++pagina; cargarPagina(); }
      else if (i == 1 && pantalla == Pantalla::Pregunta) abrirTexto(true);
      else if (i == 1) {
        seleccion = 0;
        pantalla = Pantalla::Valorar;
        dibujarPantalla();
      }
      break;
    case Pantalla::Valorar:
      if (i != 1) {
        seleccion = (seleccion + (i == 0 ? 2 : 1)) % 3;
        dibujarPantalla();
      } else if (seleccion == 2) {
        abrirTexto(true);
      } else {
        char fecha[25];
        if (!fechaDeEstudio(fecha)) mostrarMensaje("Ajusta el RTC por USB para guardar la fecha.", Pantalla::Valorar);
        else if (!storage.queueRating(tarjeta, seleccion == 0, fecha)) {
          mostrarMensaje("No se guardó la valoración. Revisa el espacio o sincroniza.", Pantalla::Valorar);
        } else if (tarjeta + 1 == storage.current().count) mostrarMensaje("Mazo completado. Resultados guardados.");
        else { ++tarjeta; abrirTexto(false); }
      }
      break;
    case Pantalla::Vincular:
      if (i == 1) {
        sincronizador.cancel();
        abrirMenu();
      }
      break;
    case Pantalla::Mensaje:
      if (i == 1) {
        if (regreso == Pantalla::Menu) abrirMenu();
        else {
          pantalla = regreso;
          dibujarPantalla();
        }
      }
      break;
    case Pantalla::Sincronizar:
      break;
  }
}

void leerBotones(uint32_t ahora) {
  for (int i = 0; i < 3; ++i) {
    const bool lectura = digitalRead(PIN_BTN[i]);
    if (lectura != lecturaBtn[i]) {
      lecturaBtn[i] = lectura;
      tBtn[i] = ahora;
    } else if (lectura != estadoBtn[i] && ahora - tBtn[i] >= 30) {
      estadoBtn[i] = lectura;
      if (lectura == LOW) accionBoton(i, ahora);
    }
  }
}

void ajustarReloj(const DateTime& date) {
  rtc.adjust(date);
  relojConfiable = true;
  ultimoSegundo = -2;
}

const char* configurarRelojWeb(const char* json) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc["utc"].is<uint32_t>() || !doc["offset"].is<int>()) return "INVALID";
  const int offset = doc["offset"].as<int>();
  if (offset < -840 || offset > 840) return "INVALID";
  const int64_t local = int64_t{doc["utc"].as<uint32_t>()} + offset * 60;
  if (local < DateTime(2024, 1, 1).unixtime() || local >= DateTime(2099, 12, 31, 23, 59, 59).unixtime() + int64_t{1}) {
    return "INVALID";
  }
  if (!rtcDisponible) return "NO_RTC";
  if (!sincronizador.setTimezoneOffset(offset)) return "STORAGE";
  ajustarReloj(DateTime(static_cast<uint32_t>(local)));
  return rtc.lostPower() ? "NO_RTC" : "OK";
}

void procesarConfiguracionWeb(const char* value) {
  unsigned long id;
  char action[12];
  int length = 0;
  if (sscanf(value, "%lu %11s%n", &id, action, &length) != 2 || !id) return;
  const char* args = value + length;
  const char* result = "INVALID";
  if (strcmp(action, "INFO") == 0 && !*args) result = "READY";
  if (strcmp(action, "CLOCK") == 0 && *args == ' ') result = configurarRelojWeb(args + 1);
  if (strcmp(action, "WIFI") == 0 && *args == ' ') {
    if (pantalla == Pantalla::Vincular || pantalla == Pantalla::RepasoActivo || pantalla == Pantalla::PomodoroActivo) {
      result = "BUSY";
    } else {
      result = sincronizador.configureNetwork(args + 1, true);
      if (!result) result = "OK";
    }
  }
  Serial.printf("ATENA %lu %s\n", id, result);
}

void procesarComando(const char* value) {
  if (strncmp(value, "ATENA ", 6) == 0) {
    procesarConfiguracionWeb(value + 6);
    return;
  }
  if (strcmp(value, "BATERIA") == 0) {
    Serial.printf("GPIO %d: %d mV. Bateria estimada: %d mV. ",
                  PIN_BATERIA, milivoltiosAdcBateria, milivoltiosAdcBateria * FACTOR_DIVISOR);
    const int porcentaje = bateria.percent();
    if (porcentaje < 0) Serial.println("Porcentaje: --%");
    else Serial.printf("Porcentaje: %d%%\n", porcentaje);
    Serial.printf("Estado de carga: %s\n", bateria.charging() ? "cargando"
                  : digitalRead(PIN_CARGA_COMPLETA) == LOW ? "completa" : "sin carga");
    return;
  }
  if (strncmp(value, "WIFI ", 5) == 0) {
    const bool saved = !sincronizador.configureNetwork(value + 5);
    if (saved && pantalla == Pantalla::Vincular) {
      sincronizador.cancel();
      mostrarMensaje("Vuelve a sincronizar para usar la red configurada.");
    }
    Serial.println(saved ? "Wi-Fi guardado." : "Configuración Wi-Fi inválida.");
    return;
  }
  if (strcmp(value, "FS INIT") == 0) {
    Serial.println(sincronizador.initializeStorage() ? "LittleFS inicializado." : "LittleFS ya está montado o requiere revisión.");
    return;
  }
  if (strncmp(value, "TZ ", 3) == 0) {
    int hours, minutes, width = 0;
    const char sign = value[3];
    const bool valid = (sign == '-' || sign == '+') &&
        sscanf(value + 4, "%2d:%2d%n", &hours, &minutes, &width) == 2 &&
        width == 5 && value[4 + width] == '\0' && hours >= 0 && hours <= 14 &&
        minutes >= 0 && minutes < 60 && (hours < 14 || minutes == 0);
    const bool saved = valid && sincronizador.setTimezoneOffset((sign == '-' ? -1 : 1) * (hours * 60 + minutes));
    Serial.println(saved ? "Desfase horario guardado." : "Usa TZ -06:00 o TZ +00:00.");
    return;
  }
  const char* clock = strncmp(value, "RTC ", 4) == 0 ? value + 4 : value;
  int year, month, day, hour, minute, second, width = 0;
  if (sscanf(clock, "%d-%d-%d %d:%d:%d%n", &year, &month, &day, &hour, &minute, &second, &width) == 6 &&
      clock[width] == '\0' && year >= 2024 && year <= 2099 && month >= 1 && month <= 12 && day >= 1 && day <= 31 &&
      hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59 && second >= 0 && second <= 59) {
    const DateTime date(year, month, day, hour, minute, second);
    if (rtcDisponible && date.isValid()) {
      ajustarReloj(date);
      Serial.println("RTC ajustado.");
      return;
    }
  }
  Serial.println("Usa BATERIA, WIFI con JSON, RTC AAAA-MM-DD HH:MM:SS, TZ -06:00 o FS INIT.");
}

void leerConsola() {
  static char line[640];
  static size_t length = 0;
  static bool tooLong = false;
  while (Serial.available()) {
    const char byte = Serial.read();
    if (byte == '\r') continue;
    if (byte == '\n') {
      if (tooLong) Serial.println("Comando demasiado largo.");
      else if (length) {
        line[length] = '\0';
        procesarComando(line);
      }
      memset(line, 0, sizeof(line));
      tooLong = false;
      length = 0;
    } else if (length < sizeof(line) - 1) line[length++] = byte;
    else tooLong = true;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  randomSeed(esp_random());
  for (const int pin : PIN_BTN) pinMode(pin, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATERIA, ADC_11db);
  pinMode(PIN_CARGANDO, INPUT_PULLUP);
  pinMode(PIN_CARGA_COMPLETA, INPUT_PULLUP);

  SPI.begin(18, -1, 23, -1);
  tft.init(ANCHO, ALTO, SPI_MODE3);
  tft.setRotation(0);
  tft.fillScreen(AtenaUi::background);
  if (!barra.getBuffer() || !lienzo.getBuffer()) {
    texto("Memoria insuficiente", BARRA_Y, 1, ST77XX_RED);
    while (true) delay(1000);
  }

  rtcDisponible = rtc.begin();
  relojConfiable = rtcDisponible && !rtc.lostPower();
  sincronizador.begin();
  utcAgenda = horaUtc();
  if (utcAgenda) --utcAgenda;
  Serial.println("USB: WIFI con JSON, RTC AAAA-MM-DD HH:MM:SS, TZ -06:00.");
  if (!storage.ready()) Serial.println("LittleFS no montado. En una placa nueva usa FS INIT.");
  leerBateria();
  actualizarBarraSuperior();
  dibujarPantalla();
}

void loop() {
  const uint32_t ahora = millis();
  leerConsola();
  leerBotones(ahora);
  if (pantalla == Pantalla::Vincular) {
    if (const char* result = sincronizador.poll(millis())) mostrarMensaje(result);
  }
  if (ahora - tUltimaBateria >= 1000) {
    tUltimaBateria = ahora;
    leerBateria();
  }
  if (ahora - tUltimaLectura >= 250) {
    tUltimaLectura = ahora;
    if (rtcDisponible && relojConfiable && rtc.lostPower()) relojConfiable = false;
    actualizarBarraSuperior();
    revisarAvisos(millis());
  }
  if (pantalla == Pantalla::RepasoActivo) actualizarRepaso(millis());
  if ((pantalla == Pantalla::Inicio || pantalla == Pantalla::PomodoroActivo) && ahora - tUltimoFrame >= 33) {
    tUltimoFrame = ahora;
    if (pantalla == Pantalla::PomodoroActivo) actualizarPomodoro(ahora);
    else {
      if (feliz && vencido(ahora, tFinFeliz)) feliz = false;
      actualizarAnimacion(ahora);
      dibujarOjos();
    }
  }
  delay(1);
}
