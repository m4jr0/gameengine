# Prism

Prism is a declarative interface definition language (IDL) with a standalone compiler written in C++20. It validates `.prism` files and generates C++ declarations or machine-readable Prism schemas. The generated C++ code uses Comet types, but Prism itself has no dependency on Comet.

## Build

Standalone builds require the CMake packages `tomlplusplus` and `nlohmann_json`.

From the Comet repository root:

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug -R '^prism_' --output-on-failure
```

CMake discovers definitions at configuration time and generates headers at build time.
Select the consumer's `<target>_prism_debug` executable in your IDE to run generation
directly with the same arguments, without building the consumer.

## Usage

```sh
build/prismc -i example.prism
build/prismc -i example.prism -g cpp -o example.generated.h --header-path example.generated.h
build/prismc -i example.prism -g cpp -o example.generated.h -g schema -o example.schema.json
build/prismc -g cpp --batch headers.tsv -g schema --batch schemas.tsv
```

Options:

- `-i, --input <file>`: source shared by all generators in single-input mode.
- `-g, --generator <name>`: start a generator group (`cpp`, `cpp-handlers`, or `schema`).
- `-o, --output <path>`: output for the current generator in single-input mode.
- `--batch <manifest>`: one manifest per generator in batch mode. Each row has three tab-separated fields for the input, output and logical header path.
- `--header-path <path>`: logical include path for the include guard.
- `-I, --import-dir <directory>`: recursively index `.prism` files (repeatable).
- `-j, --jobs <count>`: module indexing workers (default: 1).
- `--bindings <path>`: binding file for the current generator (repeatable).
- `-h, --help`: show usage.

Without a generator, Prism only validates the source and its imports.
Each subsequent `-g` starts a fresh group of output options and bindings.
Use either a shared `-i` or a separate `--batch` for every group. All groups
share the module cache, import roots and indexing settings. Output paths must
be distinct across groups. Prism checks all modules and destinations before
generation. A later generation or write failure can leave earlier files updated.

The CLI accepts up to 256 binding files totaling 16 MiB per invocation.
Repeated files count each time they are supplied.

The C++ generator accepts an optional top-level `license` string in its base
TOML bindings file. Place it before the first table.

```toml
license = "Copyright Example\nSPDX-License-Identifier: MIT"
```

Prism prefixes each line with `//` after the fixed ownership marker. Changing
the license leaves existing headers eligible for regeneration. Use line feeds
between lines and avoid trailing backslashes, which splice C++ source lines.

## Enums

Declare the integer storage type and assign every member a distinct value.
Only the integer is stored in cooked data, so reordering members preserves
explicit values. Import an enum by its qualified name like a structure.

```prism
enum Mode : u8 {
  @reserved Unknown = 0;
  @alias("walk") Walk = 2;
  @alias("dash") Dash = 9;
}

struct Movement {
  property Mode mode = Mode.Walk;
  @positive_if(mode, Mode.Dash) property u8 speed = 0;
}
```

The JSON input `{"mode":"dash","speed":3}` produces bytes `09 03`.
Member names are case-sensitive. An `@alias` replaces the authored spelling,
so `"Dash"` and the integer `9` are rejected here. Prism defaults and
conditions use the declared member name. Without an explicit default, the
first non-reserved member is selected. Use `@reserved` for native sentinels
that must be rejected by validators and excluded from authoring.

The C++ generator emits a scoped enum and three constexpr functions in its
namespace. `TryParsePrismEnum(text, value)` leaves the output unchanged on
failure. `GetPrismEnumName(value)` returns the authored spelling or a null
pointer. `ValidatePrism(value)` checks membership, including gaps and reserved
values.

## Record and property metadata

Use `@meta` before a structure or property to attach a marker or a string value. Keys
are unique dot-separated identifiers. Each tool interprets its own keys.

```prism
namespace game;

@meta("scene.component", "game.Hero")
@meta("editor.label", "Player character")
struct Player {
  property u32 health = 100;
}
```

For annotated records, generated C++ exposes
`ReflectionTraits<T>::FindMetadata(key)`. The dynamic schema equivalent is
`type.metadata.Find(key)`. Both return a null pointer for an absent key and
an empty string for a marker. Metadata adds no fields or bytes to a record.

For annotated properties use
`ReflectionTraits<T>::FindPropertyMetadata("field", key)` or
`property.metadata.Find(key)`. The C++ lookup takes the declared field name.
JSON readers use the authored spelling when locating the input value.

## Authored properties

```prism
struct Camera {
  @alias("main") @required property bool is_main = false;
  @alias("far") @greater_than(near_plane) property f32 far_plane = 100.0;
  property f32 near_plane = 0.1;
}
```

`{"main":false}` supplies the required key. Omitting `main` or supplying
`is_main` fails. An alias replaces the input spelling and must match
`[A-Za-z_][A-Za-z0-9_]*`. Each name and alias must be unique within its record.
Property comparisons, C++ members and binary serialization use declared names
and declaration order.

`@required` checks key presence in each supplied JSON object, even for
properties with defaults. An omitted optional object still gets its full
default. Use `@nonempty` to constrain the contents of a supplied string or
collection. Attach `@message` directly to a validation constraint.

Generated C++ readers can use `property.GetAuthoredName()` and
`property.authoring.is_required` from reflection. The dynamic schema reader
applies these rules during JSON parsing. Neither rule changes the size of
a record or adds a check to binary decoding.

## Property validation annotations

The compiler checks annotation syntax, types, bounds and explicit numeric
literal defaults. The C++ generator uses the same typed bounds to emit a
free `ValidatePrism` overload in each record's namespace.

```prism
namespace game;

@sized extern type Inventory<T>;

struct Settings {
  @finite @range(-180.0, 180.0) property f32 angle = 0.0;
  @min(0) @max(100) property u8 health = 100;
  @nonempty @max_length(8) property Inventory<u32> items;
}
```

- `@finite` applies to `f32` and `f64`.
- `@positive` and `@negative` are shorthand for strict lower and upper bounds of zero.
- `@exclusive_min(x)` and `@exclusive_max(y)` require strict `>` and `<` comparisons.
  They can be combined with an inclusive bound on the opposite side.
- `@min(x)`, `@max(y)` and `@range(x, y)` apply to numeric primitives.
  Bounds are inclusive and use the property's literal conversion rules.
  Each endpoint can be set only once.
- `@components(f32, x, y, z) extern type Vec3;` opts a native type into
  component-wise numeric constraints. For example, `@finite @min(0) property
  Vec3 color;` reports a negative green channel as `color.y`. List public C++
  members in authored order. The dynamic codec requires a matching
  `ScalarTuple` binding and uses its JSON index mapping for wire order.
- `@sized` declares that a native type exposes a length. Its properties can
  use `@nonempty` and `@max_length(n)`, where `n` is an unsigned integer.
  The capability follows the declaration through imports and generic use.

Relationships compare numeric properties of the same primitive type on one
record. Use `@less_than(end)`, `@less_equal(end)`, `@greater_than(start)` or
`@greater_equal(start)`. References can point forward. The compiler checks
literal defaults together and validators check relationships after all local
constraints. Conditional rules apply when an integer or enum sibling matches
the trigger, for example `@negative_if(mode, Mode.Reverse)`. Other sibling
values leave local constraints intact.

| Annotation | Requirement when triggered |
|---|---|
| `@positive_if(mode, 1)` | A numeric value greater than zero |
| `@negative_if(mode, 1)` | A signed integer or floating-point value below zero |
| `@nonzero_if(mode, 1)` | A numeric value other than zero or NaN |
| `@zero_if(mode, 1)` | A numeric value equal to zero |
| `@nonempty_if(mode, 1)` | An `@sized` value with at least one element or byte |
| `@required_if(mode, 1)` | An explicitly supplied key, even if its value equals the default |

Use `@finite` as well to reject infinity. A missing key and an explicitly
supplied zero become indistinguishable after decoding. The schema codec
checks `@required_if` on supplied JSON objects after resolving sibling values.
Generated C++ readers can call `ValidatePrismRequiredIf(record, has_key, context)`
on records carrying that rule. The callback receives the authored key,
including any alias. Ordinary `ValidatePrism` checks the resulting values.
Presence adds no fields to records or bytes to serialized data.

```prism
struct Lens {
  @finite @positive property f32 near_plane = 0.1;
  @finite @greater_than(near_plane) property f32 far_plane = 1000.0;
}
```

For relationships, `violation.related_property` retains up to 64 bytes of the
other name and `related_property_truncated` flags longer names. The bound is
the other value, or the matching integer for a conditional rule.

Annotations do not synthesize defaults. An omitted initializer or an external
constant has no literal value for the compiler to check.

Call validation explicitly after filling a C++ record. The native archive
does not call this function. Tools such as assetc enforce the same constraints
through the dynamic schema codec.

```cpp
const char* invalid_property{nullptr};
if (!ValidatePrism(settings, &invalid_property)) {
  // For example, invalid_property points to "game.Settings.angle".
  return false;
}
```

Validation stops at the first failing property in declaration order. The
optional output points to a string literal naming the failing property on
its declaring type, including for nested records. It omits array indices and
is cleared on success. Use `ValidatePrism(settings)` for a boolean alone.

An optional `@message` follows the exact constraint it explains.

```prism
struct Lens {
  @finite @positive property f32 near_plane = 0.1;
  @finite
  @greater_than(near_plane)
  @message("Move the far plane past the near plane.", "lens.far_plane")
  property f32 far_plane = 1000;
}
```

Here `@finite` keeps the automatic message. A message on `@range` applies to
both endpoints. Use separate `@min` and `@max` rules for distinct messages.
The first argument is literal UTF-8 text with JSON string escaping. It must
fit in 191 bytes and contain visible text. ASCII control characters are
forbidden. The optional second argument is a stable localization key of up
to 64 ASCII letters, digits, dots, underscores or hyphens. No placeholders
are interpreted. A constraint accepts at most one message.

For structured errors, include the header-only `support` directory on the
C++ include path. The Prism CMake targets already supply it. Generated
records include `prism/validation.h` and need no compiler or schema library.

```cpp
prism::ValidationDiagnostic diagnostic{};
if (!ValidatePrism(settings, diagnostic)) {
  const auto path{diagnostic.GetPath()};  // game.Settings.items[2].angle
  const auto& failure{diagnostic.violation};
  char reason[192]{};
  failure.Format(reason, sizeof(reason));
  // An editor can also use failure.rule, failure.actual and failure.bound.
}
```

`Format` selects the authored message if present. `FormatDefault` always
formats the rule with its values. An editor can look up `GetMessageKey()` in
its own catalog, use the structured values for localized formatting and call
`Format` if no translation exists. `GetMessage()` and `GetMessageKey()`
return empty views when absent. Both views refer to data owned by the
violation. No catalog or locale is required for validation.

The path is a view into the diagnostic, valid until the diagnostic changes
or is destroyed. It retains the last 256 bytes and sets `truncated` if a
longer path fails. `GetProperty()` extracts the leaf name. The numeric
variants retain signed and unsigned 64-bit integers, floats and doubles.
For lengths the actual value is a count (UTF-8 bytes for text). The bound
is empty for finite and nonempty checks. A range reports the endpoint
that failed. Pass `ValidatePrism(settings, &invalid_property, &diagnostic)`
to receive both the declaring property and the indexed instance path.

The dynamic `ValueCodec` operations and `ParseJsonValue` accept an optional
diagnostic pointer after the error string. Structural and syntax errors
remain in the string. The diagnostic clears on success and on errors
unrelated to constraints. The dynamic error string includes the full path.
Comet checks generated constraints when packing and unpacking generic
`PrismResource<T>` values. Raw serialization remains a separate operation.

In a C++ native type binding, `length` names the method supplying the length
(default `size`). Comet binds `GetUtf8ByteCount` for `TString` and `GetSize`
for arrays. Set `sequence = true` for a range whose first type argument is its
element type. Validation follows nested sequences of records in iteration
order. Other native types are opaque even when they expose a length.

## Prism schemas

```sh
build/prismc -i health.prism -g schema -o health.schema.json
```

The `schema` generator writes one JSON document per module. Use `-I` to resolve
imports. Generate each imported module separately for its structure definitions.
The output uses fully qualified Prism names and excludes C++ paths and bindings.

`types` lists local structures and their properties in declaration order. Simple
type references are strings. Generic references carry a name and ordered
arguments, with integer arguments encoded as typed values. A missing `default`
means no explicit initializer. Constants remain symbolic, and constructor calls
include the selected parameter types. Read integer literals with a parser that
preserves signed and unsigned 64-bit values.

Schema format 1 supports optional `metadata` on structures and properties.
Enum declarations and imports carry their storage type, members, spellings
and reserved values. Properties can specify `alias` and `required`.
Sized external types and their imports carry `sized: true`.
Constrained properties carry a `constraints` object. For example, the angle
above has `{"finite":true,"min":-180.0,"max":180.0}`. Sequence limits count
elements. Text limits count UTF-8 bytes excluding the terminator.

Annotated rules wrap their value, for example
`{"min":{"value":1,"message":"Choose a count.","key":"count.min"}}`.
A relationship carries `message` and optional `key` directly on its entry.
Unannotated rules keep their compact representation. Message metadata lives
in the schema and generated validators. It adds no bytes to cooked records.

The reader accepts only format 1. Regenerate schema documents with the
current compiler when authoring rules change or when replacing a pre-release
schema. The schema version is independent of the cooked binary layout.

## Loading schemas

Link the C++20 target `prism_schema` and include `prism/schema/registry.h`.
Pass the generated JSON buffers for a module and all its dependencies in any
order. The source names identify documents in diagnostics.

```cpp
prism::schema::Registry registry{};
const prism::schema::Source sources[]{
    {"game.schema.json", game_json},
    {"shared.schema.json", shared_json},
};
std::string error{};
if (!registry.Load(sources, error)) return false;

const auto* player{registry.FindType("game.Player")};
const auto* health{player ? player->FindProperty("health") : nullptr};
if (!health) return false;
const auto* health_type{health->type.definition};
```

The registry owns the decoded data. You can release the JSON buffers after
`Load`. A successful reload replaces all definitions and invalidates previous
pointers. A failed reload leaves them valid. Type references point directly to
their definitions, including nested generic arguments. External constants
remain symbolic until a consumer supplies their values.

## Dynamic values

Include `prism/schema/value.h` and link `prism_schema`. Given a loaded registry,
a tool can cook an authored value without compiling a C++ definition for it.

```cpp
const auto* type{registry.FindType("game.Health")};
if (!type) return false;

prism::schema::ValueCodec codec{};
prism::schema::Value value{};
std::vector<std::uint8_t> bytes{};
std::string error{};
if (!codec.Parse(*type, R"({"current":75})", value, error)) return false;
if (!codec.Serialize(*type, value, bytes, error)) return false;

prism::schema::Value decoded{};
if (!codec.Deserialize(*type, bytes, decoded, error)) return false;
```

`Parse` fills omitted optional properties recursively. `MakeDefault` builds an entire
value from defaults. Unknown keys, duplicate keys and invalid scalar conversions
fail. All four operations enforce constraints, including on resolved defaults,
and preserve the previous output on failure. Errors identify the property path
with array indices, for example `game.Player.slots[0][1].weight`. Values own
their data and can outlive the schema registry.

Register external layouts by qualified name in `codec.layouts`. A scalar alias
takes a `PrimitiveType`. `Container::Utf8`, `Container::Array` and
`Container::FixedArray` describe UTF-8 strings, sequences with one type argument
and fixed sequences with a type and an unsigned count. For symbolic constants
and constructors, supply `codec.resolve_default` or author the field explicitly.

Binary data contains only the payload. Use the same schema and layouts to read
it. Fields follow declaration order, scalars use little-endian bytes and
booleans use one byte. Dynamic sequences and strings start with a u64 element
or byte count. Fixed sequences have no length prefix. The codec rejects trailing
bytes and limits depth, value count and input or output buffer sizes.

## Cooking game data with Comet

A game can add structures without rebuilding `comet_assetc`. For example,
declare `health.prism` in the game's source directory.

```prism
namespace game;

struct Health {
  property u16 maximum = 100;
  property u16 current;
}
```

Generate one schema for each module, including imported modules. Name the
schemas relative to the asset root in `assets/player.cdata`.

```json
{
  "schemas": ["health.schema.json"],
  "type": "game.Health",
  "value": {"current": 75}
}
```

With the built tools on PATH, run the usual asset compiler after generation.

```sh
prismc -i health.prism -g schema -o assets/health.schema.json
comet_assetc -a assets -r resources -m metadata
```

The schema list must include the complete import graph, in any order. Use
`prismc -I` to resolve source imports. Regenerate affected schemas after editing
Prism sources. The cooker tracks the generated files and the data asset.
The same checks apply to schema-backed scene components and prefab overrides.
A constraint-only edit can invalidate a previously successful cook.

Comet binds `TString`, `Array`, `StaticArray`, math vectors, matrices,
quaternions and selected ID and animation types. Supply vectors as arrays,
matrices as flat column-major arrays and quaternions as `[w, x, y, z]`.
Quaternions are stored as `[x, y, z, w]`. Runtime handles have no data binding.

The uncompressed Comet resource uses the string ID of `prism:game.Health` as
its type ID and the usual path and type hash for its resource ID. The descriptor
contains the qualified type name without a terminator. The payload contains the
resource ID, type ID and serialized record. The example's record bytes are
`64 00 4b 00`. The runtime uses this same envelope.

## Loading cooked data in a game

Generate the C++ type from the same Prism declarations with Comet reflection
enabled. Include its public header and `comet/runtime/resource/resource_manager.h`.
Register each root type after the resource manager starts, before concurrent
loads. Repeating registration returns the existing handler.

```cpp
auto& resources{comet::resource::ResourceManager::Get()};
auto* health{resources.RegisterPrism<game::Health>()};
if (!health) return false;

const auto handle{health->Load(COMET_CTSTRING_VIEW("player.cdata"))};
if (!handle) return false;
const auto current{health->Get(handle)->value.current};
health->Unload(handle);
```

Later callers can use `resources.GetPrism<game::Health>()`. Each successful
load retains one reference. Keep it while borrowing the record or its
containers. Manual, scene and global loads use the usual Comet lifetimes.
The manager owns the handlers until shutdown.

The game links the native Comet serialization code. It does not need the
schema library or JSON files at runtime. The loader checks identity, qualified
name and complete payload consumption. Names do not identify schema revisions,
so regenerate C++ and recook data together after a layout change.

## Game components in scenes and prefabs

Sandbox declares `CameraControls` and `SunOrientation` in
`src/sandbox/components/sandbox_components.prism`. Its CMake target generates
the C++ headers. After changing the declarations, refresh the schema from the
repository root and recook the assets with the existing tools.

```sh
prismc -i src/sandbox/components/sandbox_components.prism -g schema -o assets/schemas/sandbox.schema.json
comet_assetc -a assets -r resources -m metadata
```

A scene or prefab lists schema paths relative to the asset root. Mark game
records with `@meta("scene.component")` to register their qualified Prism
names for authoring. With an explicit value, such as `game.Hero` above, only
that spelling is accepted. Cooked tables, runtime handlers and standalone
data resources still use `game.Player`. Names must be unique and the
`comet.scene.` prefix belongs to built-ins.

Mark each attachable record with `@meta("scene.component")`. Unmarked
helper records remain available to data resources and nested properties.

Built-in payloads declare their existing scene keys with the same annotation.
Assetc discovers their tables through `SceneDocument` reflection and checks
for duplicate keys at compile time. The runtime handler bindings stay separate.

For example, the following document sets the sun angle for Sandbox.

```json
{
  "version": 1,
  "schemas": ["schemas/sandbox.schema.json"],
  "entities": [{
    "id": "ee117b2a-2512-4c62-9c48-d193bfbf6240",
    "components": {
      "comet.sandbox.SunOrientation": {"azimuth_offset_degrees": -180}
    }
  }]
}
```

The cooker resolves a prefab's own schemas before applying overrides and
tracks those dependencies in the containing scene. It validates field names,
types and property constraints. For example, Sandbox declares its sun angle
with `@finite @range(-180, 180)`. At load time Comet also calls the generated
`ValidatePrism` on each decoded game component before invoking its handler.
This catches data cooked with older constraints without loading a schema at
runtime. The game handler checks relationships such as allowing only one sun.

### Verifying a game component with an existing assetc build

The `comet_prism_cook` regression cooks a game-defined controller through
nested prefabs. It changes a default using only a regenerated schema, then
checks that a stricter constraint rejects an override and preserves the last
successful output. It verifies the assetc executable's hash and timestamp
across these cooks. With engine tests enabled, a native game handler loads
the resulting scene using only cooked resources.

Run the fixture after building the Debug test targets.

```sh
ctest --test-dir build/linux-debug -R '^comet_prism_cook$' --output-on-failure
```

Adding a component built from supported types requires generating its schema
and building the game's C++ bindings and handler. Rebuild the game when its
native layout or validation rules change. A new native storage representation
can also require an assetc binding.

### Entity links and asset inputs

```prism
namespace game;

import comet.Array;
import comet.TString;
import comet.scene.SceneEntityId;

@meta("scene.component")
struct Patrol {
  @alias("to") @required property SceneEntityId target;
  @meta("asset.ref") property Array<TString> routes;
  @meta("asset.ref", "model") property TString model;
}
```

Include the schema for `comet.scene.SceneEntityId` alongside the component's
other imported schemas. In a scene, supply a UUID string for `to`. Links can
point forward. A prefab uses local IDs, including in override values. Assetc
remaps those IDs at each nesting level after applying the overrides and checks
that each target exists. Game records may nest links inside other records,
`Array` and `StaticArray`. Ordinary strings and runtime `comet.entity.EntityId`
handles keep their original meaning.

Use `asset.ref` on a `TString` or array of paths in a scene component or
standalone `.cdata` record. Each path must name an existing file inside the
asset root using canonical forward slashes. The optional `model` kind also
checks the file extension. Omitting an optional field records no dependency.
Assetc stores the effective paths and source timestamps in `asset_inputs`
after prefab expansion. The paths retain their normal string encoding.
Changing or removing an input invalidates its consumers on the next cook.

### Runtime handlers

Register each type using `SceneManager::RegisterComponent<T, Handler>()` during
client initialization. See `src/sandbox/scene_components.cc` for both handlers.

Comet decodes all game tables and checks their properties before evaluating
relationships. A handler can declare an optional `Relationships` alias. For
example, a player may require stats and exclude a light on the same entity.

```cpp
using Relationships = scene::ComponentRelationships<
    scene::RequireComponent<game::Stats>,
    scene::ExcludeComponent<resource::SceneResourceLight>>;
```

Use `scene::SingleOwner` to allow at most one owner of the current type in
the scene. Supply a predicate to `RequireComponent` to inspect the required
row in the same lookup. Sandbox uses this to distinguish a missing camera
from a camera that is present but is not the main view.

```cpp
scene::ComponentValidationResult CheckMainCamera(
    const resource::SceneResourceCamera& camera) {
  if (!camera.data.is_main) return {"camera controls require the main camera"};
  return {};
}

// Inside the controls handler
using Relationships =
    scene::RequireComponent<resource::SceneResourceCamera, CheckMainCamera>;
```

A handler supplies `Relationships`, `Validate(context, value)`, or both. Custom
rules implement a static `Validate(const scene::SceneComponentContext&)`.
Rules, predicates and handler validation can return `bool` or
`scene::ComponentValidationResult`. Use string literals for a failure reason
and optional related type name. An empty result means success.

Rules run in declaration order before the optional handler check. The first
failure stops loading before entity reservation. The runtime logs the component,
stable scene entity ID, cooked index and reason. Relationship checks run in the
game at load time, so assetc needs no game code.

Validation and attachment callbacks can use `context.Has<T>()` and `context.Find<T>()` for the
current entity, or `context.Find<T>(index)` for another cooked entity index.
Use the Prism record type for a game component and the cooked row type for
a built-in sparse table. For example, `context.Find<resource::SceneResourceCamera>()`
returns a row whose `data` holds the camera settings. An absent row or invalid
index returns `nullptr`. All results are read-only and borrowed. Mutual
requirements work regardless of table order because lookups never invoke
another handler.

- `Validate(context, value)` runs before entity reservation. Keep it free of
  side effects. The context provides the authored entity, its cooked index,
  and the number of owners of this type.
- `Attach(context, entity, value)` runs after built-in components have been
  queued. Copy persistent values into ECS-owned storage. The decoded record and
  its nested containers are borrowed only during loading.
- Returning `false` from attachment starts rollback through the scene fence.
  Apply changes to shared game settings once the scene reaches `Loaded`.
  Restore them on unload.

The `comet_sandbox_scene` test checks schema consistency, game validation and
input handling. The `comet_sandbox_content` test cooks the shipped scene and
models, samples both animations, and unloads the scene without a renderer.
