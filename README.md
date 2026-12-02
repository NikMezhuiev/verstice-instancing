# Verstice Instancing Interface

For developers of render engines, exporters and other 3ds Max plugins. It lets
your software read Verstice's instancers, uScatter and uBricks, as instances:
each source translated once, then placed at a transform per copy.

Without it you get each object's `GetRenderMesh()`: one mesh holding every
copy, whose memory grows with the instance count.

- **One header:** `VersticeInstancing.h`. It needs the 3ds Max SDK, 2023 or
  later, x64, and C++17. There's no library to link and no STL across the
  boundary.
- **One integration covers every Verstice instancer**, current and future.
  They all publish the interface from the same shared code, and Verstice's own
  tests read both plugins through this header.

## The products

| | uScatter | uBricks |
|---|---|---|
| What it does | Scatters copies of source objects over surfaces, along splines, inside volumes, or by hand | Lays brick meshes over walls, one copy per brick |
| Class_ID | `Class_ID(0x6b2f41a7, 0x1d9c73e5)` | `Class_ID(0x5b8e27d3, 0x4c19f6a2)` |
| SuperClass | `GEOMOBJECT_CLASS_ID` | `GEOMOBJECT_CLASS_ID` |
| 3ds Max | 2023–2027 | 2023–2027 |
| Publishes this interface from | 1.2.0 | 1.1.0 |
| Frames outlive their object from | 1.2.1 | 1.1.1 |

A uScatter field that carries the uScatter Edit modifier evaluates to a third
class, `Class_ID(0x2af95c14, 0x7b38e2a6)`, which publishes the interface too.
All three are listed in `kInstancerClassIds` in the header.

## The whole integration

```cpp
#include <VersticeInstancing.h>
using namespace verstice::instancing;

// Returns false when the node isn't ours: translate it as you always do.
bool TranslateVerstice(INode* node, TimeValue t)
{
    IInstancerV1* inst = GetInstancer(node->EvalWorldState(t).obj);
    if (inst == nullptr) return false;

    EngineInfo   engine;   engine.name = L"MyEngine"; engine.wants = kDataIds;
    FrameRequest request;  request.time = t;

    const Frame* frame = inst->begin(node, engine, request);
    if (frame == nullptr) return false;

    for (uint32_t s = 0; s < frame->sourceCount; ++s) {
        const SourceBatch& b = *frame->sources[s];
        // Translate b.node once: its geometry and material, not its transform.
        // Then place it b.count times, at b.tms[i * b.motionSamples].
    }

    inst->end(frame);
    return true;           // don't also render the object's GetRenderMesh()
}
```

The header explains each call and every field in full.

## The rules that matter

- **Ask the evaluated object**, not the base object.
- **Transforms are world space.** Each one maps the source's object space
  straight to world space, so don't apply the source node's own transform.
- **Render the instances whatever the source node's own state:** hidden, with
  **Renderable** turned off in its Object Properties, or on a hidden layer. The
  source node itself renders where it stands whenever your software would
  normally render it.
- **The instances are final.** The plugin has already applied everything the
  user set, so render every one.
- **IDs are seeds, not keys.** `kDataIds` gives a 32-bit value per instance for
  per-instance variation, such as a random colour per brick. It stays the same
  across frames and renders while the layout is unchanged. It is well
  distributed but not guaranteed unique.
- **Colours are optional.** Ask for `kDataColors` only if your materials can
  read a per-instance colour.
- **Memory is ours until `end()`.** Everything a frame points to stays valid
  until you end it, even if the scene changes in between. End every frame you
  begin.
- **Fall back cleanly.** If `GetInstancer()` or `begin()` returns `nullptr`,
  render the object's `GetRenderMesh()` as you would without this header. The
  user can turn instancing off on an object.

## What a source can be

- **A mesh or any other geometry object.** Translate it as that node.
- **A spline.** It renders only when the spline itself is renderable
  (`Object::IsRenderable()`), as anywhere else in 3ds Max.
- **A group or a scattered uScatter field** arrives already broken down into
  the nodes it is made of, each a source of its own.
- **An instancer.** If a source's own object answers `GetInstancer()`, translate
  its mesh (`GetRenderMesh()`), not its instances: those are in world space, so
  they would ignore the transform you're placing it at.
- **A light.** Version 1 carries geometry only, so lights aren't handed over.

## Checklist

- [ ] Queries `GetInstancer()` on the evaluated object of every geometry node,
      or matches `kInstancerClassIds` first.
- [ ] Translates each `SourceBatch::node` once per render and shares it between
      batches and objects that use the same node.
- [ ] Places instances with `tms`, never composing the source node's transform.
- [ ] Renders instances of source nodes that are hidden or have **Renderable**
      turned off.
- [ ] Skips `GetRenderMesh()` for an object it instanced, and falls back to it
      when `GetInstancer()` or `begin()` returns `nullptr`.
- [ ] Ends every frame.
- [ ] Optionally, exposes `ids` to per-instance randomisation, and `colors` with
      `colorAmount` to materials.

## Testing your integration

**Getting the plugins.** Both install with the Verstice Toolbox
(https://verstice.io/toolbox). The trials are free. If you're adding support for
them, write to support@verstice.io: Verstice provides licenses for that.

**Memory.** Render a field at, say, 3,000 and then 12,000 instances. With the
integration working, peak memory barely moves. Without it, it grows with the
count.

**Call counters.** After a render, from MAXScript:

```maxscript
uScatterTools.instancingCallStats $myField
uBricksTools.instancingCallStats $myWall
```

Values 9 to 12 (MAXScript counts from 1) describe this interface:

| Index | Meaning | After a correct render |
|---|---|---|
| 9 | interface published (1/0) | 1 |
| 10 | `begin()` calls | 1 or more |
| 11 | `end()` calls that released a frame | equal to 10 |
| 12 | frames open now | 0 |

Value 1 is the object's `render_instancing_mode`, and values 2 to 8 describe
the two stock interfaces below. Values 10 to 12 are kept per node, so they still
show after 3ds Max replaces the object your software visited, as it does with a
uScatter Edit object on every change. A count of 0 means your software didn't
ask for that node.

**The off switch.** `$myField.render_instancing_mode = 0` withholds every
instancing interface, this one included. Your software should then render the
object's mesh.

## Also published

Both plugins also publish the stock 3ds Max interfaces:
`MaxSDK::RenderTimeInstancing::RenderTimeInstancingInterface` (3ds Max 2023 and
later) and `IParticleObjectExt`. This interface is the one designed for the job.
If your software already reads one of the stock ones, that works too.

## Versions

- Every struct starts with `structSize`, and fields are only ever added at the
  end.
- New optional data arrives with a new `DataBits` bit.
- A change to the methods would come as a new interface with a new
  Interface_ID. `IInstancerV1` itself never changes.

The header's changelog lists what each version added.

## License

See `LICENSE.md`. In short: it's free to use for making your software read
Verstice objects. It asks that you tell Verstice before you release support and
credit the interface in your notices.

## Contact

Verstice: support@verstice.io, https://verstice.io

If you need something the interface doesn't carry, write to support@verstice.io:
extending it is better than working around it.
