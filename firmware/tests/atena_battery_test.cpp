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
}
