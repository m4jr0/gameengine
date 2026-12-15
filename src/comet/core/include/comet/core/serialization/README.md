# Binary serialization (initial contract)

The core archive layer is non-owning and allocation-free. Scalar encodings
are little-endian, signed integers use two's complement, floats use IEEE
754 binary32/binary64, and bool is one byte (0 or 1). Reflected fields are
encoded in reflection tuple order, without padding or field metadata.
The enclosing format must identify the schema/version. Existing resource
files are not changed by this implementation.

Serialize and GetSerializedSize share the same traversal. Custom
SerializationTraits<T>::Write(archive, value) must support both writer
and size archive; Read(reader, value) decodes. Primitive scalar encodings cannot be overridden. Custom traits take
precedence over reflection for other types. Unsupported types fail at compile time.
Archives retain the first error; subsequent operations fail. A failed
byte transfer does not advance the cursor. Invalid bool consumes one byte.
A failed composite read or write may leave a partially updated object or
buffer; callers must discard partial results. The caller owns the byte
range and must keep it valid. No version envelope or resource migration is implemented yet.

Scoped enums use the underlying scalar encoding. Unscoped enums require
explicit read traits because C++20 cannot distinguish fixed underlying
types from nonfixed ones generically.
Generic decoding does not validate membership in the named enumerators;
use explicit traits for domain-specific validation. Include
math_serialization.h for GLM-backed Comet math traits. Vectors encode
components in index order, matrices encode columns in index order,
and quaternions encode x, y, z, w. Math decoding assigns the destination
only after all components have been read successfully.

Include fixed_serialization.h for StaticArray<T, N> and Pair<K, V>.
Fixed arrays encode exactly N elements in index order (no count prefix);
zero-length arrays encode no bytes. Pairs encode key then value.
Both decode in place and may be partially updated on failure, avoiding
large stack temporaries and preserving existing element ownership.

EntityId is a u64 alias and uses scalar encoding. The data layer provides
resource_id_serialization.h for ResourceIdT<Tag>, encoding the raw ID
including its invalid sentinel. These codecs preserve numeric identifiers,
not the referenced object's identity across different scenes or sessions.
Scene loading will require a separate entity-reference remapping policy.

Include array_serialization.h for Array<T>. Dynamic arrays encode a u64
element count followed by recursively encoded elements. Reading nonempty
arrays requires an explicit reader allocator and cumulative allocation
and element budgets (both default to zero). The allocation budget counts
requested element storage, not allocator overhead. Scalar arrays check
remaining bytes before allocation; variable-width elements are checked
during traversal. A temporary array owns partially decoded elements and
replaces the destination only on success. Allocator failure follows the
existing Comet allocator contract. The reader allocator must outlive
decoded arrays. Budgets are not refunded on failure.

Include string_serialization.h for TString. The wire format is a u64
UTF-8 byte count followed by validated UTF-8 bytes, without a terminator.
Narrow native strings must contain UTF-8; wide native strings use UTF-16
or UTF-32 according to character width. Embedded zeroes are preserved.
The reader validates the complete byte sequence before resizing a
temporary string. Budgets charge native code units even for small strings,
plus the terminator for heap strings. Heap strings require the reader allocator, which must outlive the string.
TString retains its allocator across moves, growth and destruction.
Allocator overhead is not budgeted.

Individual schar values preserve one byte; wchar values preserve native
code-unit bits in a little-endian u32, rejecting values too wide for the
destination. tchar follows its alias and is not portable across narrow
and wide builds. These codecs do not validate complete Unicode characters.
SerializeText(archive, data, length) uses the TString wire format for
explicit-length narrow or wide text. DeserializeText(reader, data,
capacity, length) validates the payload and capacity before writing,
adds a null terminator, and publishes the decoded length on success.
Capacity includes the terminator. Input and output buffers must not overlap.
Caller-owned buffers require no allocator or allocation budget. Raw pointer
serialization is not implicit. Unicode helpers live in core/string/unicode.h.
The allocator selected by TString is retained even after trimming to SSO
or Release; it must remain valid for subsequent growth.

Include container_serialization.h for Map, HashSet, OrderedSet, RingQueue
and Bitset. Pair is already supported by fixed_serialization.h.
Maps and hash sets encode a u64 entry count and entries in iteration order;
canonical ordering is not guaranteed. Ordered sets preserve insertion order.
Duplicate keys or elements are rejected. Ring queues encode u64 capacity
and u64 size followed by FIFO elements: capacity is a behavioral limit,
not merely reserved storage. Bitsets encode a u64 bit count followed by
packed bytes, least significant bit first, with zero unused high bits.
Readers reconstruct temporary containers before replacing destinations.
Hash collection counts are limited to 2^24 because capacity calculations
use f32. Budgets charge bucket headers and estimated entry growth in
addition to logical elements; allocator overhead and cumulative internal
reallocations are not strictly bounded. Ordered-set lookup entries also
consume element budget. Bitsets charge storage words rather than bits.

Contiguous scalar arrays use bulk byte transfers on compatible little-endian
hosts (single-byte scalars also work on big-endian hosts). Bool, enums,
custom traits and aggregate types retain element traversal. Size calculation
for compatible scalar arrays is constant time. Dynamic reads still allocate
and initialize element storage before copying. Fixed scalar reads check the
whole range before modifying it. The wire format is unchanged.

Build prism_serialization_benchmark explicitly from the repository root
using the integrated preset. It compares scalar traversal with bulk array
serialization for 1 Mi elements of u32, verifies identical bytes and
decoded values, and reports mean milliseconds per operation. Read timings
include allocation and comparison. This is a microbenchmark, not a
resource-loading benchmark; optimized builds may eliminate size traversal.

DeserializeExact(reader, value) is an opt-in complete-object operation
for default-constructible, nonthrowing move-assignable types. It decodes
a temporary and rejects trailing bytes before publishing the result.
The reader cursor and budgets are not rolled back. Ordinary Deserialize
remains an in-place operation. Custom traits must return success and leave
the archive valid; false without an error becomes InvalidValue.
Composite nesting is bounded by the reader's depth limit (default 128).
Scalar and enum traversal does not consume depth. Allocator exhaustion
still follows Comet's allocator contract; budgets are not hard heap limits.
Custom traits must respect budgets and use normal traversal for recursion.

Measured on Linux GCC, 1,048,576 u32 elements, 20 repetitions:
| Operation | Debug scalar | Debug bulk | Release scalar | Release bulk |
| --- | ---: | ---: | ---: | ---: |
| Size (ms) | 34.564 | <0.001 | 0.750 | <0.001 |
| Write (ms) | 36.307 | 0.370 | 1.348 | 0.258 |
| Read (ms) | 43.549 | 1.575 | 1.787 | 1.334 |

These measurements precede S5 changes and are not whole-resource timings.

Hash collisions can cause quadratic decoding work. The decoding budgets
are storage and traversal estimates, not hard CPU or heap limits. Use
trusted inputs until a separate adversarial-work policy is implemented.

### TString allocator ownership

TString owns its heap storage, not its allocator. WithAllocator selects a
borrowed allocator explicitly; otherwise first heap growth selects the
attached thread-local allocator or the default allocator. Copy construction
selects independently of the source; copy assignment retains the destination
allocator. Move construction and move assignment transfer the source allocator
and reset the moved-from string to an unbound empty string. Move assignment
first releases the destination's old storage using its original allocator.
Deserialization publishes a temporary bound to the reader allocator, including
for SSO strings. The allocator must outlive all strings bound to it, and must
support any threads on which those strings allocate or release storage.
Detaching a thread-local allocator does not invalidate existing bindings or
extend allocator lifetime. Release frees storage but retains the binding.
