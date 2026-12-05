using UnityEngine;
using UnityEngine.UIElements;

namespace Cane.Unity
{
    public class CaneVisualElement : VisualElement
    {
        public new class UxmlFactory : UxmlFactory<CaneVisualElement, UxmlTraits> { }

        public new class UxmlTraits : VisualElement.UxmlTraits
        {
            private readonly UxmlStringAttributeDescription asset = new UxmlStringAttributeDescription { name = "asset" };
            private readonly UxmlStringAttributeDescription animation = new UxmlStringAttributeDescription { name = "initial-animation" };
            private readonly UxmlBoolAttributeDescription loop = new UxmlBoolAttributeDescription { name = "loop", defaultValue = true };
            private readonly UxmlFloatAttributeDescription timeScale = new UxmlFloatAttributeDescription { name = "time-scale", defaultValue = 1 };
            private readonly UxmlBoolAttributeDescription unscaled = new UxmlBoolAttributeDescription { name = "unscaled-time" };
            private readonly UxmlBoolAttributeDescription frozen = new UxmlBoolAttributeDescription { name = "frozen" };
            private readonly UxmlFloatAttributeDescription x = new UxmlFloatAttributeDescription { name = "view-box-x" };
            private readonly UxmlFloatAttributeDescription y = new UxmlFloatAttributeDescription { name = "view-box-y" };
            private readonly UxmlFloatAttributeDescription width = new UxmlFloatAttributeDescription { name = "view-box-width" };
            private readonly UxmlFloatAttributeDescription height = new UxmlFloatAttributeDescription { name = "view-box-height" };

            public override void Init(VisualElement element, IUxmlAttributes attributes, CreationContext context)
            {
                base.Init(element, attributes, context);
                var view = (CaneVisualElement)element;
                view.InitialAnimation = animation.GetValueFromBag(attributes, context);
                view.Loop = loop.GetValueFromBag(attributes, context);
                view.TimeScale = timeScale.GetValueFromBag(attributes, context);
                view.UnscaledTime = unscaled.GetValueFromBag(attributes, context);
                view.Frozen = frozen.GetValueFromBag(attributes, context);
                view.ViewBox = new Rect(x.GetValueFromBag(attributes, context), y.GetValueFromBag(attributes, context),
                    width.GetValueFromBag(attributes, context), height.GetValueFromBag(attributes, context));
                var path = asset.GetValueFromBag(attributes, context);
                if (!string.IsNullOrEmpty(path)) view.Asset = Resources.Load<CaneAsset>(path);
            }
        }

        public CaneAsset Asset
        {
            get => asset;
            set { if (asset != value || bound != null) { asset = value; bound = null; Rebuild(); } }
        }
        public string InitialAnimation { get; set; } = "";
        public bool Loop { get; set; } = true;
        public float TimeScale { get; set; } = 1;
        public bool UnscaledTime { get; set; }
        public bool Frozen { get; set; }
        public Rect ViewBox
        {
            get => viewBox;
            set { viewBox = value; dirty = true; }
        }
        public CanePlayer Player { get; private set; }

        private readonly Image image = new Image { pickingMode = PickingMode.Ignore };
        private readonly IVisualElementScheduledItem clock;
        private CaneAsset asset;
        private CanePlayer bound;
        private GameObject owner;
        private CaneResources resources;
        private CanePanelSurface surface;
        private Rect viewBox, initialBounds;
        private int lastFrame = -1;
        private bool dirty;

        public CaneVisualElement()
        {
            image.style.flexGrow = 1;
            hierarchy.Add(image);
            clock = schedule.Execute(Tick).Every(0);
            clock.Pause();
            RegisterCallback<AttachToPanelEvent>(_ => { Rebuild(); clock.Resume(); });
            RegisterCallback<DetachFromPanelEvent>(_ => { clock.Pause(); Release(); });
            image.RegisterCallback<GeometryChangedEvent>(_ => dirty = true);
        }

        public void Bind(CanePlayer player)
        {
            bound = player;
            asset = null;
            Rebuild();
        }

        public void Rebuild()
        {
            Release();
            if (panel == null) return;
            if (asset != null)
            {
                owner = new GameObject("Cane UI Toolkit player") { hideFlags = HideFlags.HideAndDontSave };
                Player = owner.AddComponent<CanePlayer>();
                Player.UpdateMode = UpdateMode.Manual;
                Player.Asset = asset;
                Player.Initialize();
            }
            else Player = bound;
            if (Player == null) return;
            Player.Rebuilt += PlayerRebuilt;
            Player.AfterGeometry += GeometryChanged;
            PlayerRebuilt(Player);
            if (owner != null && !string.IsNullOrEmpty(InitialAnimation))
            {
                Player.Play(InitialAnimation, Loop);
                Player.Advance(0);
            }
        }

        private void PlayerRebuilt(CanePlayer player)
        {
            surface?.ClearMaterials();
            if (resources != null) resources.TextureChanged -= TextureChanged;
            resources = player.Resources;
            if (resources != null) resources.TextureChanged += TextureChanged;
            initialBounds = default;
            if (player.Skeleton != null)
            {
                surface ??= new CanePanelSurface();
                initialBounds = surface.Upload(player);
            }
            dirty = true;
        }

        private void TextureChanged(int _) { surface?.ClearMaterials(); dirty = true; }
        private void GeometryChanged(CanePlayer _) => dirty = true;

        private void Tick()
        {
            if (owner != null && !Frozen && Application.isPlaying && lastFrame != Time.frameCount)
            {
                lastFrame = Time.frameCount;
                Player.TimeScale = TimeScale;
                Player.Advance(UnscaledTime ? Time.unscaledDeltaTime : Time.deltaTime);
            }
            if (dirty) Refresh();
        }

        public void Refresh()
        {
            dirty = false;
            if (surface == null || Player?.Skeleton == null) { image.image = null; return; }
            var size = image.contentRect.size;
            if (!(size.x > 0 && size.y > 0)) return;
            var bounds = surface.Upload(Player);
            if (initialBounds.width <= 0 || initialBounds.height <= 0) initialBounds = bounds;
            var box = viewBox.width > 0 && viewBox.height > 0 ? viewBox : initialBounds;
            if (box.width <= 0 || box.height <= 0) { image.image = null; return; }
            float density = 1;
            if (panel.contextType == ContextType.Player)
            {
                var pixel = RuntimePanelUtils.ScreenToPanel(panel, Vector2.right) - RuntimePanelUtils.ScreenToPanel(panel, Vector2.zero);
                if (pixel.magnitude > 0) density = 1 / pixel.magnitude;
            }
            image.image = surface.Render(box, size * density);
            image.MarkDirtyRepaint();
        }

        private void Release()
        {
            if (Player != null) { Player.Rebuilt -= PlayerRebuilt; Player.AfterGeometry -= GeometryChanged; }
            if (resources != null) resources.TextureChanged -= TextureChanged;
            resources = null;
            image.image = null;
            surface?.Dispose(); surface = null;
            Destroy(owner); owner = null; Player = null; lastFrame = -1;
        }

        internal static void Destroy(Object value)
        {
            if (value == null) return;
            if (Application.isPlaying) Object.Destroy(value);
            else Object.DestroyImmediate(value);
        }
    }
}
