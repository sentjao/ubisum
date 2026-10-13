#include <gtest/gtest.h>
#include "core/StateMachine.h"
#include "FakeClock.h"
#include "FakeLog.h"

using namespace ubisum;

namespace {
// Фикстура: автомат с фейковыми часами и логом.
struct Fixture {
    FakeClock    clock;
    FakeLog      log;
    StateMachine sm{clock, log};
};
} // namespace

// --- Отдельные клетки матрицы (HLD §5.3) ---

TEST(StateMachine, StartsInSetup) {
    Fixture f;
    EXPECT_EQ(f.sm.state(), State::Setup);
}

TEST(StateMachine, BindingMovesSetupToGuard) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    EXPECT_EQ(f.sm.state(), State::Guard);
}

TEST(StateMachine, MotionInGuardGoesToCheck) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::MotionStarted});
    EXPECT_EQ(f.sm.state(), State::Check);
}

TEST(StateMachine, MovementAllowedGoesToTrip) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::MotionStarted});
    f.sm.handle(Event{EventType::MovementAllowed});
    EXPECT_EQ(f.sm.state(), State::Trip);
}

TEST(StateMachine, MovementDeniedGoesToIncident) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::MotionStarted});
    f.sm.handle(Event{EventType::MovementDenied});
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(StateMachine, UnverifiableIsTreatedAsDenied) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::MotionStarted});
    f.sm.handle(Event{EventType::MovementUnverifiable});
    EXPECT_EQ(f.sm.state(), State::Incident);
}

// --- Глобальное правило TAMPER (HLD §5.3) ---

TEST(StateMachine, TamperFromGuardGoesToIncident) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::TamperA});
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(StateMachine, TamperInSetupIsIgnored) {
    Fixture f;
    f.sm.handle(Event{EventType::TamperA});
    EXPECT_EQ(f.sm.state(), State::Setup);  // в НАСТРОЙКЕ шлейфы ещё подключают
}

// --- Сценарий §21.2: владелец подходит с жетоном и уезжает ---

TEST(Scenario, OwnerWalksUpWithTokenAndRidesAway) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});           // НАСТРОЙКА -> ОХРАНА
    EXPECT_EQ(f.sm.state(), State::Guard);

    f.sm.handle(Event{EventType::MotionStarted});             // ОХРАНА -> ПРОВЕРКА
    EXPECT_EQ(f.sm.state(), State::Check);

    f.sm.handle(Event{EventType::MovementAllowed});               // ПРОВЕРКА -> ПОЕЗДКА
    EXPECT_EQ(f.sm.state(), State::Trip);

    // Байк постоял дольше autoSleepDelay -> обратно в ОХРАНУ. Без тревоги и связи.
    f.sm.handle(Event{EventType::Timer, TimerId::Autosleep});
    EXPECT_EQ(f.sm.state(), State::Guard);
}

// --- Сценарий: вор уехал, жетона нет ---

TEST(Scenario, ThiefRidesAwayWithoutToken) {
    Fixture f;
    f.sm.handle(Event{EventType::BindingComplete});
    f.sm.handle(Event{EventType::MotionStarted});
    f.sm.handle(Event{EventType::MovementAllowed});               // жетон владельца ещё рядом
    EXPECT_EQ(f.sm.state(), State::Trip);

    f.sm.handle(Event{EventType::PresenceLost});              // жетон пропал, байк едет
    EXPECT_EQ(f.sm.state(), State::Incident);
}
