// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
void r1Init();
void r1Start();
void IRAM_ATTR r1Frame(const uint32_t *channels);
bool r1Poll(bool linked,bool binding,bool failed,bool mismatch);
extern volatile uint16_t r1RadioVersion;

void r1Stage(uint32_t id);

[[noreturn]] void r1Halt(uint32_t stageId);
