#pragma once

#include "../Games/GameSimulation.h"
#include "../Libs/MCP_CAN/mcp_can.h"

void benchReceiveOutGauge(const uint8_t* packet, size_t length);
void benchBegin(GameState& game, MCP_CAN& can);
void benchRegisterRoutes();
void benchBeginWifi(const char* apName, const char* apPassword, int portalTimeout);
bool benchPollWifi();
void benchSetWifiAddress(const char* address);
void benchSetOtaHash(const char* hash);
void benchManualOverride();
void benchSendBmwFuel(MCP_CAN& can, int percent);
void benchObserveCan(unsigned long id, unsigned char length, const uint8_t* payload);
GameState benchUpdate(GameState& game);

// Hooks used by the build-time patches in prepare.py. Each one answers a single
// question so the upstream driver stays readable.
bool benchOwnsSteeringButton();       // extension drives 0x1EE itself
bool benchEfficientDynamicsActive();  // 0x0F3 byte 4 becomes 0xF6
uint8_t benchDup2c4Mode();             // 0 = MPG only, 1 = coolant only, 2 = both
unsigned long benchGaugePeriodMs();    // refresh period of 0x1A1 / 0x0F3 / 0x3FD
float benchSpeedFine(int fallback);    // unrounded speed for 0x1A1
uint16_t benchRpmWord(int fallback, uint8_t counter); // 0x0F3 bytes 1-2
uint16_t benchSpeedWord(float kmh);
