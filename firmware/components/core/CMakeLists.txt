# Pure business logic. No ESP-IDF dependencies on purpose: the empty
# REQUIRES / PRIV_REQUIRES keep this layer free of hardware.
idf_component_register(
    SRCS
        "src/StateMachine.cpp"
        "src/Ctx.cpp"
        "src/Rules.cpp"
        "src/Names.cpp"
        "src/EventKey.cpp"
        "src/Column.cpp"
        "src/transitions/StateActions.cpp"
        "src/handlers/CellTable.cpp"
        "src/handlers/CommonCells.cpp"
        "src/handlers/SetupCells.cpp"
        "src/handlers/GuardCells.cpp"
        "src/handlers/CheckCells.cpp"
        "src/handlers/TripCells.cpp"
        "src/handlers/IncidentCells.cpp"
        "src/handlers/ServiceCells.cpp"
        "src/handlers/DepletedCells.cpp"
        # Event loop and scheduler (event loop spec draft 6.1). Hardware-free
        # core: platform seams (IWakeSignal, IGateSync, ISleep, IWatchdog, ...)
        # are implemented elsewhere. The per-source port wiring and the part-II
        # state-machine changes are not here yet.
        "src/loop/ActivityRegistry.cpp"
        "src/loop/ActivitySource.cpp"
        "src/loop/CrashGuard.cpp"
        "src/loop/EventLoop.cpp"
        "src/loop/FaultRecordCompatibility.cpp"
        "src/loop/FaultRecorder.cpp"
        "src/loop/ForcedSleepPlanner.cpp"
        "src/loop/GuardLimits.cpp"
        "src/loop/LastSleepCheck.cpp"
        "src/loop/RegularSleepPlanner.cpp"
        "src/loop/SleepGate.cpp"
        "src/loop/SleepPolicy.cpp"
        "src/loop/StartFactsReader.cpp"
        "src/loop/TimerService.cpp"
        "src/loop/TimerTable.cpp"
        # The command processor: the loop's command port.
        "src/commands/CommandProcessor.cpp"
        # The time of day, from the server.
        "src/UtcClock.cpp"
        # The numbers that never repeat, the start counter, and their copy in RTC memory.
        "src/numbers/BootEpoch.cpp"
        "src/numbers/MirroredNumberStore.cpp"
        "src/numbers/NumberBlock.cpp"
        # The F1 outbox: a few items in RTC memory.
        "src/outbox/F1Outbox.cpp"
        # The session: the failed exchanges in a row, the retry ladder.
        "src/session/SessionCounters.cpp"
        # The two layers of the core and the start order (CoreAssembly).
        "src/assembly/CoreInfrastructure.cpp"
        "src/assembly/LoopPorts.cpp"
        "src/assembly/CoreAssembly.cpp"
    # ETL (Embedded Template Library) is header-only: a git submodule under
    # firmware/third_party/etl; its profile is include/etl_profile.h.
    INCLUDE_DIRS "include" "../../third_party/etl/include"
)

# A forgotten event in a handler's switch must not compile (spec 5.2, 11).
target_compile_options(${COMPONENT_LIB} PRIVATE -Wswitch-enum -Werror=switch-enum)
