using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

namespace Cane.Unity
{
    // Unity 2022 UI Toolkit accepts a texture but cannot bind per-draw blend materials.
    internal sealed class CanePanelSurface : IDisposable
    {
        private readonly MeshBuffer geometry = new MeshBuffer();
        private readonly CommandBuffer commands = new CommandBuffer { name = "Cane UI Toolkit" };
        private readonly Material panel = new Material(Resources.Load<Shader>("Cane/Panel")) { hideFlags = HideFlags.HideAndDontSave };
        private readonly Dictionary<Material, Material> materials = new Dictionary<Material, Material>();
        private readonly MaterialPropertyBlock properties = new MaterialPropertyBlock();
        private static readonly int ColorTarget = Shader.PropertyToID("_CanePanelColor");
        private RenderTexture output;

        internal Rect Upload(CanePlayer player)
        {
            geometry.Update(player.Skeleton.Frame.Draws, player.Resources, 1);
            var bounds = geometry.Mesh.bounds;
            return new Rect(bounds.min.x, bounds.min.y, bounds.size.x, bounds.size.y);
        }

        internal RenderTexture Render(Rect box, Vector2 size)
        {
            float fit = Mathf.Min(1, SystemInfo.maxTextureSize / Mathf.Max(size.x, size.y));
            int width = Mathf.Max(1, Mathf.RoundToInt(size.x * fit)), height = Mathf.Max(1, Mathf.RoundToInt(size.y * fit));
            if (output == null || output.width != width || output.height != height)
            {
                CaneVisualElement.Destroy(output);
                output = new RenderTexture(width, height, 0, RenderTextureFormat.ARGB32) {
                    name = "Cane UI Toolkit", hideFlags = HideFlags.HideAndDontSave, wrapMode = TextureWrapMode.Clamp
                };
                output.Create();
            }

            float scale = Mathf.Max(box.width / width, box.height / height);
            var half = new Vector2(width, height) * (.5f * scale);
            var center = box.center;
            var projection = Matrix4x4.Ortho(center.x - half.x, center.x + half.x, center.y - half.y, center.y + half.y, -1, 1);
            commands.Clear();
            commands.GetTemporaryRT(ColorTarget, output.descriptor, FilterMode.Bilinear);
            commands.SetRenderTarget(ColorTarget);
            commands.ClearRenderTarget(false, true, Color.clear);
            properties.SetMatrix("_CanePanelProjection", GL.GetGPUProjectionMatrix(projection, true));
            for (int i = 0; i < geometry.Materials.Count; i++)
            {
                var source = geometry.Materials[i];
                if (!materials.TryGetValue(source, out var material))
                {
                    material = new Material(panel) { hideFlags = HideFlags.HideAndDontSave };
                    material.CopyPropertiesFromMaterial(source);
                    materials.Add(source, material);
                }
                commands.DrawMesh(geometry.Mesh, Matrix4x4.identity, material, i, 0, properties);
            }
            commands.Blit(ColorTarget, output, panel, 1);
            commands.ReleaseTemporaryRT(ColorTarget);
            Graphics.ExecuteCommandBuffer(commands);
            return output;
        }

        internal void ClearMaterials()
        {
            foreach (var material in materials.Values) CaneVisualElement.Destroy(material);
            materials.Clear();
        }

        public void Dispose()
        {
            ClearMaterials();
            geometry.Dispose();
            commands.Release();
            CaneVisualElement.Destroy(panel);
            CaneVisualElement.Destroy(output);
        }
    }
}
