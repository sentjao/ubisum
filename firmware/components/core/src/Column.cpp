#include "Column.h"

namespace ubisum {

std::optional<Column> columnOf(const Position& p) {
    switch (p.powerMode) {
        case PowerMode::Depleted:
            return Column::Depleted;
        case PowerMode::Normal:
            break;
    }

    switch (p.state) {
        case State::Setup:
            if (p.movement == Movement::Stopped)
                return Column::Setup;
            return std::nullopt;
        case State::Guard:
            if (p.movement == Movement::Stopped)
                return Column::Guard;
            return std::nullopt;
        case State::Service:
            if (p.movement == Movement::Stopped)
                return Column::Service;
            return std::nullopt;
        case State::Check:
            switch (p.movement) {
                case Movement::Moving:      return Column::CheckMoving;
                case Movement::Stopped:     return Column::CheckStopped;
                case Movement::Stopped1Min: return std::nullopt;
            }
            break;
        case State::Trip:
            switch (p.movement) {
                case Movement::Moving:      return Column::TripMoving;
                case Movement::Stopped:     return Column::TripStopped;
                case Movement::Stopped1Min: return std::nullopt;
            }
            break;
        case State::Incident:
            switch (p.movement) {
                case Movement::Moving:      return Column::IncidentMoving;
                case Movement::Stopped:     return Column::IncidentStopped;
                case Movement::Stopped1Min: return Column::IncidentStopped1Min;
            }
            break;
    }
    return std::nullopt;
}

} // namespace ubisum
