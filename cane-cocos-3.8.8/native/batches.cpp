#include "bindings/manual/jsb_conversions.h"
#include "bindings/auto/jsb_scene_auto.h"
#include "plugins/Plugins.h"
#include "plugins/bus/EventBus.h"
#include "scene/Camera.h"
#include "scene/DrawBatch2D.h"
#include "scene/Pass.h"
#include "scene/RenderScene.h"

namespace {
// JSB 3.8.8 does not bind RenderScene's batch accessors. Borrow its final batches;
// all animation, geometry, materials and render graph construction stay in TS.
bool ranges(se::State &state) {
    cc::scene::Camera *camera = nullptr;
    SE_PRECONDITION2(state.args().size() == 1 && sevalue_to_native(state.args()[0], &camera, state.thisObject()), false, "Expected a camera");
    ccstd::vector<uint32_t> result;
    const auto &batches = camera->getScene()->getBatches();
    for (uint32_t i = 0; i < batches.size(); ++i) {
        const auto *batch = batches[i];
        if (!(batch->getVisFlags() & camera->getVisibility())) continue;
        uint32_t linear = 0;
        if (!batch->getPasses().empty()) {
            const auto &defines = batch->getPasses().front()->getDefines();
            const auto found = defines.find("CANE_LINEAR_BLEND");
            const bool *value = found == defines.end() ? nullptr : ccstd::get_if<bool>(&found->second);
            linear = value && *value ? 1 : 0;
        }
        if (result.empty() || result.back() != linear) {
            result.insert(result.end(), {i, i + 1, linear});
        } else result[result.size() - 2] = i + 1;
    }
    nativevalue_to_se(result, state.rval(), state.thisObject());
    return true;
}
SE_BIND_FUNC(ranges)

bool assign(se::State &state) {
    cc::scene::RenderScene *target = nullptr, *source = nullptr;
    const auto &args = state.args();
    SE_PRECONDITION2(args.size() == 4 && sevalue_to_native(args[0], &target, state.thisObject()) &&
        sevalue_to_native(args[1], &source, state.thisObject()), false, "Expected two scenes and a batch range");
    const auto &batches = source->getBatches();
    const uint32_t first = args[2].toUint32(), end = args[3].toUint32();
    SE_PRECONDITION2(first <= end && end <= batches.size(), false, "Invalid batch range");
    target->removeBatches();
    for (uint32_t i = first; i < end; ++i) target->addBatch(batches[i]);
    return true;
}
SE_BIND_FUNC(assign)

bool registerBindings(se::Object *global) {
    auto *object = se::Object::createPlainObject();
    object->defineFunction("ranges", _SE(ranges));
    object->defineFunction("assign", _SE(assign));
    global->setProperty("__caneColorBatches", se::Value(object));
    object->decRef();
    return true;
}

void load() {
    using namespace cc::plugin;
    static Listener listener(BusType::SCRIPT_ENGINE);
    listener.receive([](ScriptEngineEvent event) {
        if (event == ScriptEngineEvent::POST_INIT)
            se::ScriptEngine::getInstance()->addRegisterCallback(registerBindings);
    });
}
}
CC_PLUGIN_ENTRY(cane_color_batches, load)
