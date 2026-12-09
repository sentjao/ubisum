"""The contract's messages and size bounds, read from a buf descriptor set.

No generated Python code: the message classes are built at run time from the same
descriptor set buf compiles, so buf stays the only .proto compiler.
"""

from dataclasses import dataclass

from google.protobuf import descriptor_pb2, descriptor_pool, message_factory

from . import paths

VALIDATE_EXTENSION = "buf.validate.field"


@dataclass(frozen=True)
class Bound:
    file: str
    message: str          # full name, e.g. ubisum.device.protocol.v1.Batch
    field: str
    kind: str             # string, bytes, repeated
    rule: str             # max_bytes, len, max_len, max_items
    value: int

    @property
    def path(self) -> str:
        return f"{self.message}.{self.field}"


@dataclass(frozen=True)
class IntRange:
    """An integer field's buf.validate range (gte / lte), on the field or on a repeated field's items."""
    message: str
    field: str
    signed: bool          # int / sint / sfixed; uint / fixed are not
    low: int | None
    high: int | None

    @property
    def path(self) -> str:
        return f"{self.message}.{self.field}"


INTEGER_KINDS = ("int32", "int64", "uint32", "uint64", "sint32", "sint64",
                 "fixed32", "fixed64", "sfixed32", "sfixed64")


def _range(rules):
    """Whether the rules' type is signed, and their gte / lte, if `rules` holds integer rules."""
    for kind in INTEGER_KINDS:
        if rules.HasField(kind):
            kind_rules = getattr(rules, kind)
            unsigned = kind.startswith(("uint", "fixed"))
            low = kind_rules.gte if kind_rules.HasField("gte") else (0 if unsigned else None)
            high = kind_rules.lte if kind_rules.HasField("lte") else None
            return (not unsigned, low, high)
    return None


class Schema:
    def __init__(self, descriptor_set: descriptor_pb2.FileDescriptorSet):
        self.descriptor_set = descriptor_set
        self.pool = descriptor_pool.DescriptorPool()
        for file in descriptor_set.file:
            self.pool.Add(file)
        names = [file.name for file in descriptor_set.file]
        self.classes = message_factory.GetMessageClassesForFiles(names, self.pool)

    def message_class(self, full_name: str):
        return self.classes[full_name]

    def own_files(self) -> list[descriptor_pb2.FileDescriptorProto]:
        return [file for file in self.descriptor_set.file if file.name in paths.PROTO_FILES]

    def bounds(self) -> list[Bound]:
        """Every buf.validate size bound of the contract's own files, in file order."""
        options_class = self.classes["google.protobuf.FieldOptions"]
        extension = self.pool.FindExtensionByName(VALIDATE_EXTENSION)
        found = []
        for file in self.own_files():
            for message, prefix in messages(file):
                for field in message.field:
                    options = options_class.FromString(field.options.SerializeToString())
                    if not options.HasExtension(extension):
                        continue
                    rules = options.Extensions[extension]
                    for kind in ("string", "bytes", "repeated"):
                        if not rules.HasField(kind):
                            continue
                        for rule_field, value in getattr(rules, kind).ListFields():
                            if rule_field.name == "items":
                                continue    # the items' own rules: int_ranges()
                            found.append(Bound(file.name, f"{prefix}.{message.name}", field.name,
                                               kind, rule_field.name, int(value)))
        return found

    def int_ranges(self) -> list[IntRange]:
        """Every buf.validate integer range of the contract's own files, in file order."""
        options_class = self.classes["google.protobuf.FieldOptions"]
        extension = self.pool.FindExtensionByName(VALIDATE_EXTENSION)
        found = []
        for file in self.own_files():
            for message, prefix in messages(file):
                for field in message.field:
                    options = options_class.FromString(field.options.SerializeToString())
                    if not options.HasExtension(extension):
                        continue
                    rules = options.Extensions[extension]
                    if rules.HasField("repeated") and rules.repeated.HasField("items"):
                        rules = rules.repeated.items
                    found_range = _range(rules)
                    if found_range is not None:
                        found.append(IntRange(f"{prefix}.{message.name}", field.name, *found_range))
        return found


def messages(file: descriptor_pb2.FileDescriptorProto):
    """Every message of a file, nested ones included, with its parent's full name."""
    stack = [(message, file.package) for message in file.message_type]
    while stack:
        message, prefix = stack.pop(0)
        yield message, prefix
        stack.extend((nested, f"{prefix}.{message.name}") for nested in message.nested_type)
