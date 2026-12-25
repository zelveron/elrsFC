// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
void r1Init();
void r1Start();
bool r1TestBoot();
void IRAM_ATTR r1Frame(const uint32_t *channels,uint8_t aux);
bool r1Poll(bool linked,bool binding,bool failed,bool mismatch,uint8_t lq,uint8_t rssi,int8_t snr);
extern volatile uint16_t r1RadioVersion;

void r1Stage(uint32_t id);

[[noreturn]] void r1Halt(uint32_t stageId);

uint8_t r1Downlink(uint8_t *payload, uint32_t now);
