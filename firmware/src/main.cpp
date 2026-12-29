// greenhouse-edge-node firmware. All decisions live in the portable core (../core); this file
// will hold only drivers, tasks and Wi-Fi.

#include <Arduino.h>

#include "gh/controller.hpp"
#include "gh/version.hpp"

static gh::Controller controller;

void setup() {
  Serial.begin(115200);
  Serial.printf("greenhouse-edge-node %s\n", gh::kVersion);
}

void loop() { delay(1000); }
