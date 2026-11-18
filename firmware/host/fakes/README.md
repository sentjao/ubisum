# Host fakes

## Contents
- [Layout](#layout)
- [loop/](#loop)
- [services/](#services)
- [commands/](#commands)
- [assembly/](#assembly)

## Layout

One class per file, in a folder by the seam it fakes; everything in the
folders is in the namespace `ubisum::fakes` (a test says
`using namespace ubisum::fakes;`). A test includes the files it uses; there are
no headers that only collect others. The shared helpers at the top
(`CallJournal.h`, `CommandEvent.h`) and the Sibyl's matrix (`MatrixSibylla.h`,
`MatrixOutcome.h`, namespace `ubisum::sibylla`) stay where they are.

## loop/

Host-side fakes for the event-loop core (event loop spec section 15). Each
fake is a hand-written stand-in for a platform seam; where ordering matters,
several fakes append to one shared log (`Log`) so a test can assert the
sequence.

Two kinds: plain fakes that record calls for single-threaded tests, and
"Host*" stand-ins with real synchronisation (std::mutex, condition variable)
for the multi-threaded tests -- they behave like the board's primitives.

## services/

Fakes of every service the state machine calls. Each one writes its calls
with side effects into the shared CallJournal; queries are not journaled.

## commands/

Fakes around the command processor: a reply's commands, the machine's two
read-only views, the two intakes, and the reply delivery of the loop's pass.

## assembly/

The whole core as app_main wires it, with only the outside world faked:
`Assembly` (one life of app_main) on a `World` (what survives a life), and
the rig's own services. `Assembly.h` describes it.
