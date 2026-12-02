#pragma once

#include "AtenaStorage.h"
#include "AtenaPomodoro.h"
#include "AtenaAgenda.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>

class AtenaSync {
 public:
  explicit AtenaSync(AtenaStorage& storage) : storage(storage) {}

  void begin();
  const char* configureNetwork(const char* json, bool verify = false);
  bool initializeStorage();
  int timezoneOffset() { return settings.getInt("utcOffset", -360); }
  bool setTimezoneOffset(int minutes);
  bool isWiFiConnected() const;
  const char* start(time_t utc, void (*onConnected)());
  const char* poll(uint32_t now);
  void cancel();
  const String& pairingCode() const { return code; }
  size_t pomodoroCount() const { return pomodoros.count; }
  PomodoroMinutes pomodoro(size_t index) const { return pomodoros.entries[index]; }
  AtenaAgenda& agenda() { return reviewAgenda; }

 private:
  AtenaStorage& storage;
  Preferences settings;
  bool configured = false;
  String deviceId;
  String token;
  String code;
  String pairingId;
  String pollToken;
  uint32_t nextPoll = 0;
  uint32_t pairingDeadline = 0;
  uint32_t pollInterval = 5000;
  static constexpr size_t maxPomodoros = 64;
  static constexpr uint32_t maxMinutes = 2147483647;
  struct SavedPomodoros {
    char device[37];
    uint8_t count;
    PomodoroMinutes entries[maxPomodoros];
  };
  SavedPomodoros pomodoros{};
  AtenaAgenda reviewAgenda;
  String syncMessage;

  bool connectWiFi();
  bool connectWiFi(const char* ssid, const char* password);
  bool sendEvents();
  bool confirm(const AtenaStorage::Deck& deck);
  bool download(uint32_t version, uint32_t bytes);
  int jsonRequest(const char* method, const String& path, const String& auth, const String& body,
                  JsonDocument& output, size_t maximum = 4096);
  const char* startPairing();
  const char* synchronize();
  const char* synchronizeDeck(JsonDocument& manifest);
  bool synchronizePomodoros();
  bool synchronizeAgenda();
  bool sendReviewResults();
  void loadPomodoros();
  const char* finish(const char* message);
};
