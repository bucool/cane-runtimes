#include "editor.hpp"
#include "asset.hpp"
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/resource_loader.hpp>

namespace cane_godot {

void CaneExportPlugin::_export_file(const String& path, const String& type, const PackedStringArray&) {
  if (type != "CaneAsset" && (path.get_extension() != "json" || !is_cane_file(path))) return;
  Ref<CaneAsset> asset = ResourceLoader::get_singleton()->load(path, "CaneAsset");
  if (asset.is_null() || !asset->is_valid()) return;
  if (path.get_extension() != "json" && path.get_extension() != "cane2") return;
  // Preserve atlas bytes, including premultiplied transparent texels. The usual
  // Godot texture import is still available to unrelated scene resources.
  for (const auto& page : asset->data()->textures) {
    const auto page_path = path.get_base_dir().path_join(String::utf8(page.path.c_str())).simplify_path();
    if (pages_.insert(page_path.utf8().get_data()).second) add_file(page_path, FileAccess::get_file_as_bytes(page_path), false);
  }
}
void CaneEditorPlugin::_enter_tree() { exporter_.instantiate(); add_export_plugin(exporter_); }
void CaneEditorPlugin::_exit_tree() { remove_export_plugin(exporter_); exporter_.unref(); }

}
