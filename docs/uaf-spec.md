# Axmol Unified Asset Format (UAF) v1

**2026 revision · Axmol 3.0.0+**

A `.uaf` file describes one scene or reusable subtree (prefab) in UTF-8 JSON
without a BOM. Editors save the source document directly. The runtime builds
an `ax::Node` tree from it, expanding each prefab instance independently.

The [v1 schema](uaf-schema-v1.json) defines the allowed fields, types and value
ranges. Its `$schema` URI identifies Draft 2020-12 of the JSON Schema standard;
it is not the UAF revision date. This specification defines identity, ordering
and how references resolve.

## 1. Document

A minimal scene needs four fields and one node.

```json
{
  "format": "axmol-uaf",
  "version": 1,
  "kind": "scene",
  "nodes": [
    { "id": 1, "parent-id": 0, "type": "scene" }
  ]
}
```

`format` and `version` identify the file format. A v1 loader must reject any
other signature or version. `kind` determines which root is valid.

| `kind` | Root with `parent-id` equal to `0` |
| --- | --- |
| `scene` | The document's only `scene` node |
| `prefab` | Any concrete built-in or extension node except `scene`. The entire prefab must be free of `scene` nodes. |

Two optional fields support editors. `$schema` is a URI reference to the schema.
`meta` holds editor data, such as `"designResolution": [1280, 720]` for preview
width and height in points. Tools may add tool-specific keys; editors should
preserve unfamiliar keys. The runtime ignores this object.

Use unique keys in every JSON object. Omit empty `meta`, `props` and `overrides`.
Object key order has no effect. Breaking format changes require a new `version`.

## 2. Nodes and identity

`nodes` is a flat array. Every record has `id`, `parent-id` and `type`.
A concrete node may also have a string `name` and a `props` object. A
`prefab.instance` has `source` and optional `overrides` instead.

- **Identity.** Each `id` is unique within its file and ranges from `1` to
  `18446744073709551615` (`2^64 − 1`). Preserve it across edits, renames,
  reordering and reparenting. Avoid reusing deleted IDs, since other files may
  still reference them.
- **Hierarchy.** Exactly one record has `parent-id` equal to `0`. Every other
  `parent-id` names a concrete node in the same file. Following parent links
  must reach the root. These links fully define the tree. There is no separate
  `root` or `children` field.
- **Order.** A child may precede its parent. Attach siblings in their relative
  array order, including prefab roots at their instances' positions. This
  preserves insertion order for layout and breaks ties in `localZOrder`.
- **Precision.** Encode `id`, `parent-id` and every `target` element as unsigned
  decimal JSON integers. Parse, validate and save them losslessly as `uint64_t`
  or equivalent. For example, JavaScript `Number` rounds `9007199254740993` to
  `9007199254740992`. Use a lossless JSON parser and writer for such IDs.

## 3. Prefab instances

An instance is a leaf in the host file. Its `source` must resolve to a valid
`.uaf` prefab. The instance's ID belongs to the host. The source keeps its own
ID space. Save only the reference and any changes on that instance.

### Example — `ui/hud.uaf`

```json
{
  "format": "axmol-uaf",
  "version": 1,
  "kind": "prefab",
  "nodes": [
    { "id": 1, "parent-id": 0, "type": "ui.layout", "name": "HudRoot",
      "props": { "contentSize": [320, 120], "layoutType": "vertical" } },
    { "id": 2, "parent-id": 1, "type": "ui.layout", "name": "Header",
      "props": { "contentSize": [320, 48] } },
    { "id": 3, "parent-id": 1, "type": "ui.layout", "name": "Footer",
      "props": { "contentSize": [320, 72] } },
    { "id": 4, "parent-id": 2, "type": "ui.text", "name": "StatusText",
      "props": { "text": "Ready", "fontSize": 24 } }
  ]
}
```

### Example — `scenes/main.uaf`

Both instances use the same HUD. Only `HudA` changes the status text.

```json
{
  "format": "axmol-uaf",
  "version": 1,
  "kind": "scene",
  "nodes": [
    { "id": 9007199254740993, "parent-id": 0, "type": "scene" },
    {
      "id": 30, "parent-id": 9007199254740993, "type": "prefab.instance",
      "source": "ui/hud.uaf",
      "overrides": [
        { "target": [1], "name": "HudA", "props": { "position": [40, 560] } },
        { "target": [4], "props": { "text": "Paused" } }
      ]
    },
    {
      "id": 31, "parent-id": 9007199254740993, "type": "prefab.instance",
      "source": "ui/hud.uaf",
      "overrides": [
        { "target": [1], "name": "HudB", "props": { "position": [920, 560] } }
      ]
    }
  ]
}
```

### Targeting, precedence and revert

Each override requires a unique `target` within its instance and at least one
of `name` or `props`. All changes, including root names and positions, use this
same mechanism. Instances cannot add, delete or reparent source nodes.

| `target` | Resolution starting in `source` |
| --- | --- |
| `[1]` | Concrete node `1`, the root in this example. The root ID may differ in other files. |
| `[4]` | Concrete node `4` anywhere in the source, regardless of its parents. |
| `[10, 2]` | Enter nested instance `10` and select concrete node `2` in its source. |

Each intermediate ID crosses one prefab boundary. The final ID must identify
one concrete node. The path excludes the host instance ID and ordinary ancestors.

Apply changes from the innermost instance outward. For each `props` key, the
outermost supplied value replaces the entire value, including arrays and objects.
Other keys retain their inherited values. The same precedence applies to `name`.
To revert, remove the changed key or `name`. Remove any resulting empty `props`,
empty override entry and empty `overrides` array. `null` never means revert.

**Round-trip check.** Move node `4` from `Header` to `Footer` in `ui/hud.uaf`
and change its text to `Online`. After reload both instances place the text in
`Footer`. `HudA` still shows `Paused` and `HudB` shows `Online`. Removing the
`[4]` entry makes `HudA` show `Online` while preserving its name and position.

## 4. Types and values

Built-ins map directly to Axmol classes. The schema lists the properties for
one type in each branch of `concreteNode`. All built-ins share node properties.
Every `ui.*` type also inherits widget properties. Unspecified properties keep
their Axmol defaults unless inherited from a prefab.

| UAF type | Axmol class |
| --- | --- |
| `scene` | `ax::Scene` |
| `node` | `ax::Node` |
| `sprite` | `ax::Sprite` |
| `label` | `ax::Label` |
| `ui.widget` | `ax::ui::Widget` |
| `ui.layout` | `ax::ui::LayoutGroup` |
| `ui.image` | `ax::ui::ImageView` |
| `ui.text` | `ax::ui::Text` |
| `ui.button` | `ax::ui::Button` |
| `ui.checkbox` | `ax::ui::CheckBox` |
| `ui.slider` | `ax::ui::Slider` |
| `ui.loading-bar` | `ax::ui::LoadingBar` |
| `ui.scroll-view` | `ax::ui::ScrollView` |
| `ui.list-view` | `ax::ui::ListView` |
| `ui.input-field` | `ax::ui::InputField` |

| Value | Encoding |
| --- | --- |
| Vector, size | `[x, y]`, `[width, height]`. Dimensions are nonnegative. A scalar `scale` applies to both axes. |
| Rectangle, margin | `[x, y, width, height]`, `[left, top, right, bottom]`. `capInsets` is a rectangle. |
| Color | `"#RRGGBB"` (opaque) or `"#RRGGBBAA"`. Decode RGBA bytes directly. `Color32::fromHex` expects alpha first for eight digits. |
| Texture | `"ui/play.png"` for a local image, or `{ "path": "ui/play.png", "source": "local" }` / `{ "path": "play", "source": "plist" }` when the source is explicit. A string is shorthand for `local`. |
| Font | `fontName` and `titleFontName` take a family name or a font asset path. |

Resolve asset paths from the project's `Content/` search roots. Use `/` between
nonempty segments. Absolute paths, `.` and `..` segments, backslashes, colons
and control characters are invalid. For example, a scene in `scenes/` references
`ui/hud.uaf` directly.

Apply the merged properties independently of JSON key order. Set `color` before
`opacity` so explicit opacity wins over alpha. Set a slider's `maxPercent`
(default `100`) before `percent`. Widget `pointerEnabled` controls input and
`propagatePointerEvents` controls pointer-event forwarding to parents. `autoSize`
lets content determine the widget's size.

### Extensions

Use a namespaced type such as `x.game.health-bar` for a custom node. The schema
checks the type name and record shape. A registered factory defines and validates
its `props`, including overrides. Built-in properties and record fields remain
closed to unknown keys. An editor without the factory may display a placeholder
and must preserve the record when saving.

## 5. Validation beyond the schema

1. Index records by lossless ID and collect siblings in array order. Reject
   duplicate IDs, missing parents, instance parents and parent cycles.
2. Resolve every `source`. Reject missing or invalid prefabs and any asset
   already on the active reference path. Separate instances may reuse a source.
3. Reject duplicate target paths within an instance. For a stale target, warn
   and skip that entry at runtime. Editors should preserve the entry until the
   author removes or repairs it.
4. Validate replacements against the resolved type and check the merged values
   before constructing nodes. Reject invalid properties and unregistered runtime
   types. For sliders, `percent` must not exceed the effective `maxPercent`.
