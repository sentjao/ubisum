# The ports of the event sources

## Contents
- [The narrow interfaces](#the-narrow-interfaces)
- [The ports](#the-ports)

## The narrow interfaces

The narrow ports of the event sources (`I*Events`). Each source gets only its
own port in its constructor: it cannot put another source's event, and finding
the callers of motionStarted() finds its one sender. One method per event type,
named after it; the event's data are the parameters. The source puts an
event inside its own operation (ActivitySource::runOperation), so that the
loop, once it sees the source idle, already sees the event.

The port puts the event into its buffer and rings the loop; it never waits.
The timer port is not here: its one writer, the timer service, is part of
the loop and writes TypeSetPort directly. Nor are the commands: nobody puts
them -- the loop takes them from the command processor.

## The ports

The ports behind the narrow interfaces (`*Port`). Each port is two
things: its source's interface, which builds the event and puts it into the
port's buffer, and an IEventPort, through which the loop takes it. How many
buffers a port has is its own business: the loop sees one port.

The buffers keep the port contract (CircularPortBuffer, `PortBuffers.h`): put
under the port's lock, release it, record a replaced message, ring.
