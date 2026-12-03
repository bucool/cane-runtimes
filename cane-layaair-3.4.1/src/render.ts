import type { Batch } from "./batch.js";

/** Laya render submission, also used for segments separated by mounted game objects. */
export class CaneRender extends Laya.BaseRenderNode2D {
  declare _struct: Laya.IRenderStruct2D;
  declare _spriteShaderData: Laya.ShaderData;
  _renderElements: Laya.IRenderElement2D[] = [];
  _materials: Laya.Material[] = [];
  private readonly uniforms = ["BaseRender2D"];
  private submitted: readonly Batch[] = [];
  private first = 0;
  private end = 0;

  submit(batches: readonly Batch[], first = 0, end = batches.length): void {
    this.submitted = batches; this.first = first; this.end = end;
    this.boundsChange = true;
    for (let i = first; i < end; i++) {
      const element = batches[i]!.element;
      element.value2DShaderData = this._spriteShaderData;
      element.nodeCommonMap = this.uniforms;
      element.owner = this._struct;
      element.renderStateIsBySprite = false;
      this._renderElements[i - first] = element;
    }
    this._renderElements.length = end - first;
    this._struct.renderElements = this._renderElements;
    this._notifyDataChange();
  }

  override get rect(): Laya.Vector4 {
    if (this.boundsChange) {
      let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
      for (let i = this.first; i < this.end; i++) {
        const bounds = this.submitted[i]!.bounds;
        minX = Math.min(minX, bounds.x); minY = Math.min(minY, bounds.y);
        maxX = Math.max(maxX, bounds.right); maxY = Math.max(maxY, bounds.bottom);
      }
      if (this.end > this.first) this._rect.setValue(minX, minY, maxX, maxY);
      else this._rect.setValue(0, 0, 0, 0);
      this.boundsChange = false;
    }
    return this._rect;
  }

  protected override _createRenderHandle(): Laya.IMesh2DRenderDataHandle {
    return Laya.LayaGL.render2DRenderPassFactory.createMesh2DRenderDataHandle();
  }
  protected override _initDefaultRenderData(): void {
    const handle = this._renderHandle as Laya.IMesh2DRenderDataHandle;
    handle.baseColor = new Laya.Color(1, 1, 1, 1);
    handle.baseTexture = Laya.Texture2D.whiteTexture;
    handle.tilingOffset = new Laya.Vector4(0, 0, 1, 1);
  }
  override renderUpdate(): void { this._updateLight(); }
  protected override _onDestroy(): void {
    // Geometry belongs to the owning skeleton, including temporarily inactive segments.
    this._renderElements.length = 0;
    super._onDestroy();
  }
}
