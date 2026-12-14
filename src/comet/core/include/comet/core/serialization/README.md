# Binary serialization (initial contract)

The core archive layer is non-owning and allocation-free. Scalar encodings
are little-endian, signed integers use two's complement, floats use IEEE
754 binary32/binary64, and bool is one byte (0 or 1). Reflected fields are
encoded in reflection tuple order, without padding or field metadata.
The enclosing format must identify the schema/version. Existing resource
files are not changed by this implementation.

Serialize and GetSerializedSize share the same traversal. Custom
SerializationTraits<T>::Write(archive, value) must support both writer
and size archive; Read(reader, value) decodes. Custom traits take
precedence over reflection. Unsupported types fail at compile time.
Archives retain the first error; subsequent operations fail. A failed
byte transfer does not advance the cursor. Invalid bool consumes one byte.
A failed composite read or write may leave a partially updated object or
buffer; callers must discard partial results. The caller owns the byte
range and must keep it valid. No allocation, container, string,
version envelope or resource migration is implemented yet. Planned
collection counts are u64 and strings will use UTF-8 bytes.

Enums with fixed underlying types use the underlying scalar encoding.
Generic decoding does not validate membership in the named enumerators;
use explicit traits for domain-specific validation. Include
math_serialization.h for GLM-backed Comet math traits. Vectors encode
components in index order, matrices encode columns in index order,
and quaternions encode x, y, z, w. Math decoding assigns the destination
only after all components have been read successfully.
