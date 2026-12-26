"""The case methods: one method per invalid sample - a base sample, one mutation,
the expected verdicts.

A base is always a good sample made by a real writer: our batch writer (its
PC test commits the good batches) or the backend's reply writer (it commits the
good replies' payloads, which the generator signs). No case exists before its
base does: the batch and envelope cases come with the batch writer, the reply
and command cases with the backend's first good replies.

    @case("invalid/reply/too-many-commands")
    def too_many_commands():
        ...
        return Case(message=..., payload_decode="ok", device=DeviceVerdict(...), server=...)
"""

from collections.abc import Callable

from .verdicts import Case

REGISTRY: dict[str, Callable[[], Case]] = {}


def case(name: str):
    """Registers a case method under its sample name (a path below samples/protocol/v1/)."""
    def register(method: Callable[[], Case]):
        if name in REGISTRY:
            raise ValueError(f"two case methods for {name}")
        if not name.startswith("invalid/"):
            raise ValueError(f"{name}: a case is an invalid sample; good samples come from the writers")
        REGISTRY[name] = method
        return method
    return register


# The case modules register themselves on import.
from . import reply_cases  # noqa: E402,F401
