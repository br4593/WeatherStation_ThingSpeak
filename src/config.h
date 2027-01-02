#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

// Fixed hardware and safety limits. Everything that can be changed on the /config
// page is in lib/station_logic/settings_schema.h.

// ---- Pins ----
constexpr uint8_t k_u8PinBuiltinLed = 2;
constexpr uint8_t k_u8PinConfigButton = 15; // pressed = LOW
constexpr uint8_t k_u8PinRedLed = 18;
constexpr uint8_t k_u8PinGreenLed = 19;
constexpr uint8_t k_u8PinSda = 21;
constexpr uint8_t k_u8PinScl = 22;

// ---- I2C ----
constexpr uint32_t k_u32I2cClockHz = 100000;
constexpr uint8_t k_u8AddressRain = 0x1D;

// ---- ADS1115 channels ----
constexpr uint8_t k_u8ChannelWindDirection = 0;
constexpr uint8_t k_u8ChannelWindSpeed = 1;

// ---- Intervals ----
constexpr uint32_t k_u32SecondMs = 1000;
constexpr uint32_t k_u32MinuteMs = 60 * k_u32SecondMs;

constexpr uint32_t k_u32SensorCheckMs = 30 * k_u32SecondMs;
constexpr uint32_t k_u32JumpCheckMs = 10 * k_u32SecondMs; // read again after a jump
constexpr uint32_t k_u32AdcTimeoutMs = 50;
constexpr uint32_t k_u32WindSampleMs = 1 * k_u32SecondMs;
constexpr uint32_t k_u32RainSampleMs = 10 * k_u32SecondMs;
constexpr uint32_t k_u32RainSaveMs = 5 * k_u32MinuteMs; // limits flash wear
// A little under 30 minutes, so that every third point of the charts is saved
constexpr uint32_t k_u32FileSaveMs = 29 * k_u32MinuteMs; // limits flash wear
constexpr uint32_t k_u32RainSettleMs = 1000;
constexpr uint32_t k_u32RainTestSampleMs = 1 * k_u32SecondMs; // in maintenance
constexpr uint32_t k_u32NtpRetryMs = 1 * k_u32MinuteMs;
constexpr uint32_t k_u32SerialReportMs = 1 * k_u32MinuteMs;

constexpr uint32_t k_u32WifiSignalMs = 10 * k_u32SecondMs;
constexpr uint32_t k_u32WifiReconnectMs = 30 * k_u32SecondMs;
constexpr uint32_t k_u32ConnectTimeoutS = 30; // must stay below the watchdog timeout
constexpr uint32_t k_u32PortalTimeoutS = 180;
constexpr uint32_t k_u32PortalMaxMs = 15 * k_u32MinuteMs; // even if a phone stays connected
constexpr uint32_t k_u32ButtonPollMs = 20;

constexpr uint32_t k_u32RequestGapMs = 16 * k_u32SecondMs; // ThingSpeak: 15 s at least
constexpr uint32_t k_u32NoReplyRestartMs = 120 * k_u32MinuteMs; // ThingSpeak never answered

// The slowest possible upload (DNS, connect, TLS, reply) takes about 55 s.
constexpr uint32_t k_u32WatchdogTimeoutS = 90;
constexpr uint32_t k_u32ConfirmFirmwareMs = 2 * k_u32MinuteMs;

#endif // CONFIG_H
