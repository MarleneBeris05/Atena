#include <cassert>

#include "../Atena/AtenaBattery.h"

int main() {
  AtenaBattery battery;
  assert(battery.percent() == -1);
  battery.update(3700);
  battery.update(3706);
  assert(battery.percent() == -1);
  battery.update(3694);
  assert(battery.percent() == 40);

  battery.update(3800);
  assert(battery.percent() == 45);
  for (int i = 0; i < 24; ++i) battery.update(3800);
  assert(battery.percent() == 60);

  battery.update(0);
  assert(battery.percent() == -1);
  for (int i = 0; i < 3; ++i) battery.update(2900);
  assert(battery.percent() == 0);
  battery.update(4400);
  assert(battery.percent() == -1);
  for (int i = 0; i < 3; ++i) battery.update(4200);
  assert(battery.percent() == 100);

  using Charge = AtenaBattery::Charge;
  AtenaBattery charging;
  for (int i = 0; i < 3; ++i) charging.update(3800);
  assert(charging.percent() == 60 && !charging.charging());
  for (int i = 0; i < 15; ++i) charging.update(4100, Charge::Charging);
  assert(charging.percent() == 60 && charging.charging());
  for (int i = 0; i < 24; ++i) charging.update(4190, Charge::Charging);
  assert(charging.percent() > 60 && charging.percent() < 100);
  const int previous = charging.percent();
  charging.update(4400, Charge::Charging);
  assert(charging.percent() == previous);
  charging.update(4200, Charge::Full);
  assert(charging.percent() == 100 && !charging.charging());
  for (int i = 0; i < 3; ++i) charging.update(3900);
  assert(charging.percent() == 75 && !charging.charging());

  AtenaBattery plateau;
  for (int i = 0; i < 3; ++i) plateau.update(3800);
  for (int i = 0; i < 30; ++i) plateau.update(4200, Charge::Charging);
  assert(plateau.percent() == 60 && plateau.charging());
  plateau.update(4200, Charge::Full);
  assert(plateau.percent() == 100);

  AtenaBattery startedWhileCharging;
  for (int i = 0; i < 10; ++i) startedWhileCharging.update(4200, Charge::Charging);
  assert(startedWhileCharging.percent() == -1 && startedWhileCharging.charging());
  startedWhileCharging.update(4200, Charge::Full);
  assert(startedWhileCharging.percent() == 100);
}
