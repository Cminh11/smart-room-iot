#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include "../firmware/shared/room_state.h"

using namespace smartroom;

static SensorPacket packet(uint32_t seq=1, float t=27.0f, float h=65.0f,
                           uint8_t valid=1, uint8_t mock=1) {
    SensorPacket p = {};
    p.magic=SENSOR_MAGIC; p.sequence=seq; p.temperature=t;
    p.humidity=h; p.valid=valid; p.simulated=mock;
    return p;
}

int main() {
    RoomState state;
    assert(!state.sensorFresh(0, 15000));
    assert(!state.hasSensorPacket());
    assert(!state.fanOn() && !state.lightOn());
    assert(state.acceptSensor(packet(1), 100));
    assert(state.sequence()==1 && state.sensorSimulated());
    assert(state.sensorFresh(15100, 15000));
    assert(!state.sensorFresh(15101, 15000));
    assert(!state.acceptSensor(packet(1), 200)); // repeated sequence
    assert(!state.acceptSensor(packet(0), 200)); // zero not valid
    assert(!state.acceptSensor(packet(2, NAN, 60), 200));
    assert(!state.acceptSensor(packet(2, 20, 101), 200));
    assert(!state.acceptSensor(packet(2, -41, 50), 200));
    assert(!state.acceptSensor(packet(2, 86, 50), 200));
    auto bad = packet(2); bad.magic = 3;
    assert(!state.acceptSensor(bad, 200));
    bad = packet(2); bad.reserved = 1;
    assert(!state.acceptSensor(bad, 200));
    bad = packet(2); bad.simulated = 2;
    assert(!state.acceptSensor(bad, 200));
    assert(state.sequence() == 1); // rejects cannot overwrite last data
    assert(state.acceptSensor(packet(2,0,0,0), 300)); // explicit sensor error
    assert(!state.sensorFresh(300,15000));
    state.setControl(true,true,false,false);
    assert(state.fanOn() && !state.lightOn());
    state.setControl(false,false,true,true);
    assert(state.fanOn() && state.lightOn());
    state.setControl(true,false,true,false);
    assert(!state.fanOn() && !state.lightOn());
    RoomState rollover;
    assert(rollover.acceptSensor(packet(UINT32_MAX-1), UINT32_MAX-2));
    assert(rollover.acceptSensor(packet(UINT32_MAX), UINT32_MAX-1));
    assert(rollover.acceptSensor(packet(1), 4)); // sequence rollover
    assert(rollover.sensorFresh(7, 10)); // millis wraparound
    assert(!rollover.acceptSensor(packet(UINT32_MAX), 8)); // old after wrap

    // Sensor restarts after a long run; rejects must not prolong recovery.
    RoomState restart;
    assert(restart.acceptSensor(packet(521), 1000, 15000));
    restart.setControl(true,true,true,true);
    assert(!restart.acceptSensor(packet(1), 2000, 15000));
    assert(!restart.acceptSensor(packet(2), 7000, 15000));
    assert(!restart.acceptSensor(packet(3), 15999, 15000));
    assert(!restart.acceptSensor(packet(4, NAN, 60), 16000, 15000));
    assert(restart.acceptSensor(packet(4), 17000, 15000));
    assert(restart.sequence() == 4 && restart.sensorFresh(17000, 15000));
    assert(restart.fanOn() && restart.lightOn());
    assert(!restart.acceptSensor(packet(4), 17001, 15000));
    assert(!restart.acceptSensor(packet(3), 17002, 15000));
    assert(restart.acceptSensor(packet(5), 22000, 15000));

    RoomState timeout_wrap;
    assert(timeout_wrap.acceptSensor(packet(100), UINT32_MAX-99, 15000));
    assert(!timeout_wrap.acceptSensor(packet(1), 14899, 15000));
    assert(timeout_wrap.acceptSensor(packet(2), 14900, 15000));

    RoomState custom_timeout;
    assert(custom_timeout.acceptSensor(packet(100), 100, 1000));
    assert(!custom_timeout.acceptSensor(packet(1), 1099, 1000));
    assert(custom_timeout.acceptSensor(packet(2), 1100, 1000));

    std::cout << "RoomState native C++ assertions passed\n";
}
