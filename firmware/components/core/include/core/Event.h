#pragma once

namespace ubisum {

// Именованные таймеры (HLD §5.2, E_TIMER).
enum class TimerId {
    None,
    Autosleep,     // T_AUTOSLEEP — стоянка дольше autoSleepDelay
    Presence,      // T_PRESENCE
    GrantRecheck,  // T_GRANT_RECHECK
    Heartbeat,     // T_HEARTBEAT
    Gnss,          // T_GNSS
};

// Тип события (HLD §5.2). Событие несёт факт, а не приказ.
enum class EventType {
    BindingComplete,   // привязка завершена
    MotionStarted,     // E_MOTION_STARTED
    MotionStopped,     // E_MOTION_STOPPED
    MovementAllowed,       // E_MOVEMENT_ALLOWED
    MovementDenied,        // E_MOVEMENT_DENIED
    MovementUnverifiable,  // E_MOVEMENT_UNVERIFIABLE («нельзя проверить» = «не разрешено»)
    PresenceLost,      // E_PRESENCE_LOST — разорвано BLE-соединение с жетоном
    TamperA,           // E_TAMPER_A — разрыв шлейфа A
    TamperB,           // E_TAMPER_B — разрыв шлейфа B
    Timer,             // E_TIMER — сработал таймер (какой — в поле timer)
};

// Событие: тип плюс, для таймеров, какой именно таймер сработал.
struct Event {
    EventType type;
    union {
        TimerId timer = TimerId::None;  // значимо только при type == Timer
    };

    explicit Event(EventType t) : type(t) {}
    Event(EventType t, TimerId id) : type(t), timer(id) {}
};

const char* eventName(EventType e);

} // namespace ubisum
