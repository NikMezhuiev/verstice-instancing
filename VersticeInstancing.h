// VersticeInstancing.h - the Verstice Instancing Interface, for render engines,
// exporters and other 3ds Max plugins.
// API version 1.
//
// Copyright (c) 2026 Verstice. All rights reserved.
// Use of this header is governed by LICENSE.md, distributed with it.
//
// ---------------------------------------------------------------------------
// WHAT IT IS
//
// Verstice's 3ds Max instancers (uScatter, uBricks) are scene objects that
// place many copies of a few source nodes. This header lets other software
// read those copies directly, as instances: one translated source plus a
// transform per copy. Without it you get the object's GetRenderMesh(),
// a single mesh holding every copy, whose memory grows with the scene.
//
// One integration covers every Verstice instancer, current and future: they
// all publish this interface from the same shared code.
//
// The header needs only the 3ds Max SDK (2023 and later) and C++17. There is
// no library to link and no STL across the boundary.
//
// ---------------------------------------------------------------------------
// HOW TO USE IT
//
//   using namespace verstice::instancing;
//
//   Object* obj = node->EvalWorldState(t).obj;
//   if (IInstancerV1* inst = GetInstancer(obj)) {
//       EngineInfo   engine;  engine.name = L"MyEngine"; engine.version = 1;
//                             engine.wants = kDataIds;
//       FrameRequest request; request.time = t;
//       if (const Frame* f = inst->begin(node, engine, request)) {
//           for (uint32_t s = 0; s < f->sourceCount; ++s) {
//               const SourceBatch& b = *f->sources[s];
//               // Translate b.node once, as you would translate that node.
//               // Place it b.count times: b.tms[i * b.motionSamples].
//           }
//           inst->end(f);
//       }
//       // Don't call obj->GetRenderMesh() for this node.
//   }
//
// README.md has the same as a function, and a checklist.
//
// ---------------------------------------------------------------------------
// THE RULES
//
// Finding it
//   * Ask the EVALUATED object (node->EvalWorldState(t).obj), not the base
//     object. A uScatter field carrying the uScatter Edit modifier evaluates to
//     a different class, which publishes the interface too.
//   * GetInstancer() returns nullptr for any object that is not ours, so it is
//     safe to call on every geometry object. An engine that dispatches by
//     class can match kInstancerClassIds first.
//   * When GetInstancer() returns nullptr, or begin() returns nullptr, render
//     the object as you would without this interface (GetRenderMesh). The
//     user can turn instancing off on an object, and it then answers nullptr.
//
// Sources
//   * A source is a scene node. Translate it as you would translate that node:
//     its evaluated object, its material (node->GetMtl()), its map channels.
//   * Do NOT apply the source node's own transform. Each instance transform
//     maps the source's object space straight to world space.
//   * Render the instances whatever the source node's own hidden, renderable
//     or layer state. The source node itself still renders where it stands
//     whenever your engine would normally render it; the instances are extra.
//   * The same node may be a source of several objects. Translating it once
//     and sharing it is correct.
//   * A source can be a spline. It renders only when the spline itself is
//     renderable (Object::IsRenderable()), as anywhere else in 3ds Max.
//   * A 3ds Max group, or a scattered uScatter field, arrives already broken
//     down into the nodes it is made of, each a source of its own.
//   * If a source's own object answers GetInstancer(), translate its mesh
//     (GetRenderMesh), not its instances: those are in world space, so they
//     would ignore the transform you are placing it at.
//   * Lights are not handed over: version 1 carries geometry only.
//
// Instances
//   * They are final. The plugin has already applied everything the user set
//     (rows switched off, empty rows, density). Render every one.
//   * Transforms can contain non-uniform scale, and uScatter can mirror (a
//     negative determinant). Handle them as you would a node transform.
//   * IDs (kDataIds) are a 32-bit seed per instance for per-instance
//     variation such as a random colour per brick. They stay the same across
//     animation frames and between renders while the object's layout is
//     unchanged. They are well distributed but not guaranteed unique: use them
//     as seeds, not as keys.
//   * Colours (kDataColors) are optional. uScatter can give each instance a
//     colour from a range the user sets, to be blended over the material by
//     Frame::colorAmount. If your engine has no way for a material to read a
//     per-instance colour, don't ask for them: the instances render correctly
//     without them.
//
// Motion blur
//   * Ask for N transforms across the shutter (FrameRequest::motionSamples).
//     You get either N, evenly spaced from shutter.Start() to shutter.End(),
//     or 1: one transform per instance, at FrameRequest::time, to render
//     without instance motion blur. Frame::motionSamples says which.
//     Transforms are instance-major: tms[i * motionSamples + sample].
//   * uScatter and uBricks give 1 today.
//
// Lifetime and threads
//   * Everything a Frame points to belongs to the plugin and stays valid until
//     you call end() with that frame, even if the scene changes in between.
//     Copy what you need, or keep the frame open until you're done.
//   * Call end() once for every frame you get. A frame you never end is freed
//     when the scene is reset or another scene is opened.
//   * Call begin() and end() from the thread that evaluates the scene, as for
//     any other object evaluation (normally 3ds Max's main thread). Reading an
//     open frame is safe from any thread.
//   * One object can have several frames open at once (for example one object
//     shared by several nodes). Each frame is independent.
//
// Interactive rendering
//   * Frame::valid says how long the result holds (FOREVER for an object that
//     is not animated). Frame::revision is a hash of the frame's content: two
//     frames with the same revision hold the same instances, so an engine can
//     keep what it built when a change notification turns out to change
//     nothing.
//
// Versioning
//   * Every struct starts with structSize. Fill it as declared (the default
//     member initialisers do) and the other side reads only what both know.
//     Fields are only ever added at the end.
//   * New optional data comes with a DataBits bit. Frame::provides says which
//     ones a frame actually filled.
//   * A change to the methods of IInstancerV1 would come as a new interface
//     with a new Interface_ID. IInstancerV1 itself never changes.
//
// ---------------------------------------------------------------------------
// CHANGELOG
//
//   1  (27 Nov 2026)  First version.
//
// ---------------------------------------------------------------------------
// CONTACT
//
//   Verstice, support@verstice.io

#pragma once

#include <baseinterface.h>   // BaseInterface, Interface_ID
#include <object.h>          // Object, INode, Class_ID, Interval, TimeValue
#include <geom/matrix3.h>    // Matrix3
#include <geom/color.h>      // Color

#include <cstdint>

// The interface, as Object::GetInterface(Interface_ID) answers it.
#define VERSTICE_INSTANCER_V1_INTERFACE Interface_ID(0xcfd977e6, 0x0aa705a0)

namespace verstice::instancing {

// The version of this header.
inline constexpr uint32_t kApiVersion = 1;

// Optional data an engine can ask for (EngineInfo::wants) and a frame says it
// filled (Frame::provides). Transforms are always given.
enum DataBits : uint32_t
{
    kDataIds    = 1u << 0,   // SourceBatch::ids
    kDataColors = 1u << 1,   // SourceBatch::colors, with Frame::colorAmount
};

// Who is asking, and for what. Filled by the engine.
struct EngineInfo
{
    uint32_t       structSize = sizeof(EngineInfo);
    uint32_t       apiVersion = kApiVersion;   // the header version the engine was built with
    const wchar_t* name       = nullptr;       // the engine's name, e.g. L"MyEngine"; for logs and support
    uint32_t       version    = 0;             // the engine's own version, in any encoding it likes
    uint32_t       wants      = 0;             // DataBits
    uint32_t       reserved   = 0;
};

// What to evaluate. Filled by the engine.
struct FrameRequest
{
    uint32_t  structSize    = sizeof(FrameRequest);
    TimeValue time          = 0;         // the render time
    Interval  shutter;                   // shutter open to close; empty (the default) = no motion blur
    uint32_t  motionSamples = 1;         // transforms wanted per instance across the shutter, 1 or more
    uint32_t  reserved      = 0;
    INode*    camera        = nullptr;   // the render camera, if there is one; may be nullptr
};

// One source and every instance of it. Filled by the plugin.
struct SourceBatch
{
    uint32_t        structSize    = sizeof(SourceBatch);
    uint32_t        count         = 0;         // instances of this source; never 0
    INode*          node          = nullptr;   // the source; never nullptr
    uint32_t        motionSamples = 1;         // transforms per instance, same as Frame::motionSamples
    uint32_t        reserved      = 0;
    const Matrix3*  tms           = nullptr;   // count * motionSamples; source object space to world
    const uint32_t* ids           = nullptr;   // count, when Frame::provides has kDataIds; else nullptr
    const Color*    colors        = nullptr;   // count, when Frame::provides has kDataColors; else nullptr
};

// One evaluation of one object. Filled by the plugin, read-only to the engine,
// valid until end().
struct Frame
{
    uint32_t                  structSize    = sizeof(Frame);
    uint32_t                  apiVersion    = kApiVersion;   // the version the plugin implements
    uint32_t                  provides      = 0;             // DataBits this frame filled
    uint32_t                  motionSamples = 1;             // FrameRequest::motionSamples, or 1 (no blur given)
    uint32_t                  sourceCount   = 0;             // may be 0: the object has nothing to render
    uint32_t                  reserved0     = 0;
    const SourceBatch* const* sources       = nullptr;       // sourceCount pointers
    uint64_t                  instanceCount = 0;             // across all sources
    uint64_t                  revision      = 0;             // a hash of the content; equal = same instances
    Interval                  valid;                         // how long this result holds
    float                     colorAmount   = 0.0f;          // 0..1, how strongly colours blend over the material
    uint32_t                  reserved1     = 0;
};

// The interface. Owned by the plugin: never delete it.
class IInstancerV1 : public BaseInterface
{
public:
    Interface_ID GetID() override { return VERSTICE_INSTANCER_V1_INTERFACE; }

    // The header version the plugin implements: 1 or later.
    virtual uint32_t apiVersion() const = 0;

    // Evaluate the object on `node` and return its instances. `node` is the
    // node being rendered, whose evaluated object answered GetInstancer().
    // Returns nullptr only when the object cannot give instances at all; then
    // render it as you would without this interface.
    virtual const Frame* begin(INode* node, const EngineInfo& engine, const FrameRequest& request) = 0;

    // Release a frame begin() returned. Every pointer in it becomes invalid.
    virtual void end(const Frame* frame) = 0;
};

// The interface on an evaluated object, or nullptr when it has none.
inline IInstancerV1* GetInstancer(Object* const evaluated)
{
    if (evaluated == nullptr) {
        return nullptr;
    }
    BaseInterface* const bi = evaluated->GetInterface(VERSTICE_INSTANCER_V1_INTERFACE);
    IInstancerV1* const inst = static_cast<IInstancerV1*>(bi);
    return (inst != nullptr && inst->apiVersion() >= 1) ? inst : nullptr;
}

// Every class that publishes the interface, all GEOMOBJECT_CLASS_ID, for
// engines that dispatch by class. New products are added here.
inline const Class_ID kInstancerClassIds[] = {
    Class_ID(0x6b2f41a7, 0x1d9c73e5),   // uScatter
    Class_ID(0x2af95c14, 0x7b38e2a6),   // uScatter with the uScatter Edit modifier (evaluated object)
    Class_ID(0x5b8e27d3, 0x4c19f6a2),   // uBricks
};

inline bool IsInstancerClass(const Class_ID& id)
{
    for (const Class_ID& c : kInstancerClassIds) {
        if (c == id) {
            return true;
        }
    }
    return false;
}

} // namespace verstice::instancing
