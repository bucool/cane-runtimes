#include "asset.hpp"
#include "nodes.hpp"
#include "mount.hpp"
#include "editor.hpp"
#include <godot_cpp/godot.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/editor_plugin_registration.hpp>

namespace cane_godot {
static Ref<CaneFormatLoader> loader;
static void initialize(ModuleInitializationLevel level) {
  if (level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
    GDREGISTER_INTERNAL_CLASS(CaneExportPlugin);
    GDREGISTER_INTERNAL_CLASS(CaneEditorPlugin);
    EditorPlugins::add_by_type<CaneEditorPlugin>();
    return;
  }
  if (level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
  GDREGISTER_CLASS(CaneAsset);
  GDREGISTER_CLASS(CaneTrackEntry);
  GDREGISTER_CLASS(CanePlayer);
  GDREGISTER_CLASS(CaneSprite);
  GDREGISTER_CLASS(CaneControl);
  GDREGISTER_CLASS(CaneMount);
  GDREGISTER_INTERNAL_CLASS(CaneFormatLoader);
  loader.instantiate();
  ResourceLoader::get_singleton()->add_resource_format_loader(loader, true);
}
static void terminate(ModuleInitializationLevel level) {
  if (level == MODULE_INITIALIZATION_LEVEL_EDITOR) { EditorPlugins::remove_by_type<CaneEditorPlugin>(); return; }
  if (level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
  ResourceLoader::get_singleton()->remove_resource_format_loader(loader);
  loader.unref();
}
}

extern "C" {
GDExtensionBool GDE_EXPORT cane_library_init(GDExtensionInterfaceGetProcAddress get_proc_address, GDExtensionClassLibraryPtr library, GDExtensionInitialization* initialization) {
  godot::GDExtensionBinding::InitObject init(get_proc_address, library, initialization);
  init.register_initializer(cane_godot::initialize);
  init.register_terminator(cane_godot::terminate);
  init.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
  return init.init();
}
}
