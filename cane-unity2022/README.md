# Cane for Unity 2022.3 LTS

Use this package in a Unity 2022.3 project with the same `.json` or `.caneb` export and atlas images as the Unity 6 adapter. The two integrations share the native C# Core, importer, scene player, mesh renderer, Canvas components and Timeline tracks.

## Install from a checkout

In **Window → Package Manager → + → Add package from disk**, select these manifests in order from the same checkout:

1. `cane-csharp/cane-core/package.json`
2. `cane-unity/package.json`
3. `cane-unity2022/package.json`

Copy the animation and its atlas into `Assets`, keeping their relative paths. Unity imports `.caneb` automatically. For `.json`, select the TextAsset and choose **Assets → Cane → Create from JSON**. Select the imported Cane asset and choose **Create scene character**. The [scene player guide](../cane-unity/README.md) covers playback, skins, bone control, events, attachments and colliders. Canvas uses uGUI, and Timeline tracks require Timeline 1.7 or newer.

| Integration | Unity 2022.3 package |
| --- | --- |
| Built-in renderer, Canvas and UI Toolkit | Included with the installation above |
| Universal Render Pipeline | [Install the URP 14 package](Integrations~/urp/README.md) from `cane-unity2022/Integrations~/urp/package.json` |
| Addressables | [Install the Addressables 1.22 package](Integrations~/addressables/README.md) from `cane-unity2022/Integrations~/addressables/package.json` |

Choose the optional packages for your editor version. Both editions use the same URP and Addressables package IDs so existing serialized references can follow a switch between them.
When upgrading to Unity 6, remove `com.cane.unity2022` before installing `com.cane.unity.uitoolkit`. Both provide the `Cane.Unity.UIToolkit` assembly.

## UI Toolkit

Add a `Cane.Unity.CaneVisualElement` to a UXML document or create it in C#. In UXML, `asset` is the extensionless path of a Cane asset in a Unity `Resources` folder. In C#, assign any imported `CaneAsset` to `Asset`, or call `Bind(player)` to display a player owned by the game.

```xml
<ui:UXML xmlns:ui="UnityEngine.UIElements" xmlns:cane="Cane.Unity">
    <cane:CaneVisualElement asset="Characters/Hero" initial-animation="walk" loop="true"
        style="width: 320px; height: 240px;" />
</ui:UXML>
```

The control fits the initial pose. Set `ViewBox` in C#, or the UXML attributes `view-box-x`, `view-box-y`, `view-box-width` and `view-box-height`, to fix the framing. `Frozen`, `TimeScale` and `UnscaledTime` control an owned player. A bound player keeps its own clock.

Unity 2022 UI Toolkit draws the character into a reusable render texture. Slot blend modes operate against earlier slots of that character. The panel then composites the resulting image with normal alpha. Use the scene renderer or Canvas when a slot must blend directly with other scene or UI objects.
