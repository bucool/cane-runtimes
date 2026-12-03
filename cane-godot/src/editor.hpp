#pragma once

#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/editor_export_plugin.hpp>
#include <unordered_set>
#include <string>

namespace cane_godot {
using namespace godot;

class CaneExportPlugin : public EditorExportPlugin {
  GDCLASS(CaneExportPlugin, EditorExportPlugin)
  std::unordered_set<std::string> pages_;
protected:
  static void _bind_methods() {}
public:
  String _get_name() const override { return "Cane"; }
  void _export_begin(const PackedStringArray&, bool, const String&, uint32_t) override { pages_.clear(); }
  void _export_file(const String& path, const String& type, const PackedStringArray& features) override;
};
class CaneEditorPlugin : public EditorPlugin {
  GDCLASS(CaneEditorPlugin, EditorPlugin)
  Ref<CaneExportPlugin> exporter_;
protected:
  static void _bind_methods() {}
public:
  void _enter_tree() override;
  void _exit_tree() override;
};

}
