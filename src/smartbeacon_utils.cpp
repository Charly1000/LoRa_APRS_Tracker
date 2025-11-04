/* Copyright (C) 2025 Ricardo Guzman - CA2RXU
 * 
 * This file is part of LoRa APRS Tracker.
 * 
 * LoRa APRS Tracker is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or 
 * (at your option) any later version.
 * 
 * LoRa APRS Tracker is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS Tracker. If not, see <https://www.gnu.org/licenses/>.
 */

#include "smartbeacon_utils.h"
#include "configuration.h"
#include "winlink_utils.h"

extern Configuration    Config;
extern Beacon           *currentBeacon;
extern bool             smartBeaconActive;
extern uint32_t         txInterval;
extern uint32_t         lastTxTime;
extern bool             sendUpdate;
extern uint8_t          winlinkStatus;


SmartBeaconValues   currentSmartBeaconValues;
byte                smartBeaconSettingsIndex    = 10;
bool                wxRequestStatus             = false;
uint32_t            wxRequestTime               = 0;


SmartBeaconValues   smartBeaconSettings[3] = {
    {120,  3, 60, 15,  50, 20, 12, 60},     // Runner settings  = SLOW
    {120,  5, 60, 40, 100, 12, 12, 60},     // Bike settings    = MEDIUM
    {120, 10, 60, 70, 100, 12, 10, 80}      // Car settings     = FAST
};


namespace SMARTBEACON_Utils {

    // Hysteresis state to prevent interval flapping at thresholds
    enum SpeedState { STATE_SLOW, STATE_MEDIUM, STATE_FAST };
    static SpeedState lastSpeedState = STATE_MEDIUM;
    static const int SPEED_HYSTERESIS = 2; // km/h hysteresis band

    void checkSettings(byte index) {
        if (smartBeaconSettingsIndex != index) {
            currentSmartBeaconValues = smartBeaconSettings[index];
            smartBeaconSettingsIndex = index;
            lastSpeedState = STATE_MEDIUM; // Reset state on settings change
        }
    }

    void checkInterval(int speed) {
        if (!smartBeaconActive) return;

        // Get thresholds
        int slowThreshold = currentSmartBeaconValues.slowSpeed;
        int fastThreshold = currentSmartBeaconValues.fastSpeed;

        // Apply hysteresis to prevent rapid state changes at boundaries
        switch(lastSpeedState) {
            case STATE_SLOW:
                if (speed < slowThreshold + SPEED_HYSTERESIS) {
                    txInterval = currentSmartBeaconValues.slowRate * 1000UL;
                    return;
                }
                lastSpeedState = STATE_MEDIUM;
                break;

            case STATE_FAST:
                if (speed > fastThreshold - SPEED_HYSTERESIS) {
                    txInterval = currentSmartBeaconValues.fastRate * 1000UL;
                    return;
                }
                lastSpeedState = STATE_MEDIUM;
                break;

            case STATE_MEDIUM:
                if (speed < slowThreshold - SPEED_HYSTERESIS) {
                    lastSpeedState = STATE_SLOW;
                    txInterval = currentSmartBeaconValues.slowRate * 1000UL;
                    return;
                } else if (speed > fastThreshold + SPEED_HYSTERESIS) {
                    lastSpeedState = STATE_FAST;
                    txInterval = currentSmartBeaconValues.fastRate * 1000UL;
                    return;
                }
                break;
        }

        // Medium speed range: Use interpolation with float for accuracy
        float intervalFloat = static_cast<float>(currentSmartBeaconValues.fastSpeed) *
                             currentSmartBeaconValues.fastRate / speed;
        txInterval = min(currentSmartBeaconValues.slowRate,
                        static_cast<int>(intervalFloat)) * 1000UL;
    }

    void checkFixedBeaconTime() {
        if (!smartBeaconActive) {
            uint32_t lastTxSmartBeacon = millis() - lastTxTime;
            if (lastTxSmartBeacon >= Config.nonSmartBeaconRate * 60 * 1000) sendUpdate = true;
        }
    }

    void checkState() {
        if (wxRequestStatus && (millis() - wxRequestTime) > 20000) wxRequestStatus = false;
        smartBeaconActive = (winlinkStatus == 0 && !wxRequestStatus) ? currentBeacon->smartBeaconActive : false;
    }
    
}