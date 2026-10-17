#include "CheckMovingHandler.h"
#include "CheckStoppedHandler.h"
#include "DepletedHandler.h"
#include "GuardHandler.h"
#include "IncidentMovingHandler.h"
#include "IncidentStopped1MinHandler.h"
#include "IncidentStoppedHandler.h"
#include "InvalidPairHandler.h"
#include "ServiceHandler.h"
#include "SetupHandler.h"
#include "TripMovingHandler.h"
#include "TripStoppedHandler.h"

namespace ubisum::handlers {

namespace {

// One instance of each, ready at build time (constinit): no heap, no order of
// static initialization to think about. They have no fields, so one instance
// serves every call.
constinit const SetupHandler               kSetup;
constinit const GuardHandler               kGuard;
constinit const CheckMovingHandler         kCheckMoving;
constinit const CheckStoppedHandler        kCheckStopped;
constinit const TripMovingHandler          kTripMoving;
constinit const TripStoppedHandler         kTripStopped;
constinit const IncidentMovingHandler      kIncidentMoving;
constinit const IncidentStoppedHandler     kIncidentStopped;
constinit const IncidentStopped1MinHandler kIncidentStopped1Min;
constinit const ServiceHandler             kService;
constinit const DepletedHandler            kDepleted;
constinit const InvalidPairHandler         kInvalidPair;

} // namespace

const IStateHandler& select(State s, Movement m, PowerMode p) {
    switch (p) {
        case PowerMode::Depleted:
            return kDepleted;  // One handler for every state: a freeze.
        case PowerMode::Normal:
            break;
    }

    switch (s) {
        case State::Setup:
            if (m == Movement::Stopped) return kSetup;
            return kInvalidPair;
        case State::Guard:
            if (m == Movement::Stopped) return kGuard;
            return kInvalidPair;
        case State::Service:
            if (m == Movement::Stopped) return kService;
            return kInvalidPair;
        case State::Check:
            switch (m) {
                case Movement::Moving:      return kCheckMoving;
                case Movement::Stopped:     return kCheckStopped;
                case Movement::Stopped1Min: return kInvalidPair;
            }
            break;
        case State::Trip:
            switch (m) {
                case Movement::Moving:      return kTripMoving;
                case Movement::Stopped:     return kTripStopped;
                case Movement::Stopped1Min: return kInvalidPair;
            }
            break;
        case State::Incident:
            switch (m) {
                case Movement::Moving:      return kIncidentMoving;
                case Movement::Stopped:     return kIncidentStopped;
                case Movement::Stopped1Min: return kIncidentStopped1Min;
            }
            break;
    }
    return kInvalidPair;
}

} // namespace ubisum::handlers
