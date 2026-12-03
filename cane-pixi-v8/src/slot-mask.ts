import {ClippingBoundary,type AttachmentFrame} from "@cane-runtime/core";
import {AlphaMask,Container,Graphics} from "pixi.js";

/** The mask is a sibling of the bone follower, in skeleton coordinates. */
export class SlotMask {
  private readonly boundary=new ClippingBoundary();
  private readonly points:number[]=[];
  private graphics:Graphics|null=null;
  private inverse=false;
  private isolated=false;

  update(frame:AttachmentFrame,slot:number,container:Container,before=false):void {
    if(!container.visible || !frame.clipping(slot,before,this.boundary)) {
      container.mask=null;
      if(this.graphics)this.graphics.visible=false;
      return;
    }
    const vertices=this.boundary.vertices;
    let changed=this.points.length!==vertices.length;
    this.points.length=vertices.length;
    for(let i=0;i<vertices.length;i+=2) {
      const x=vertices[i]!,y=-vertices[i+1]!;
      if(this.points[i]!==x || this.points[i+1]!==y)changed=true;
      this.points[i]=x;this.points[i+1]=y;
    }
    const graphics=this.graphics??(this.graphics=container.parent!.addChild(new Graphics()));
    if(changed) {
      graphics.clear();
      if(this.points.length>=6)graphics.poly(this.points).fill(0xffffff);
    }
    graphics.visible=true;
    // Pixi's stencil stack assumes positive parent masks. Isolate only nested
    // inverse combinations; ordinary slot masks keep the direct stencil path.
    let isolated=false;
    for(let parent=container.parent;parent;parent=parent.parent) {
      if(parent.mask && (this.boundary.inverse || parent._maskOptions?.inverse)) {isolated=true;break;}
    }
    if(container.mask!==graphics || this.inverse!==this.boundary.inverse || this.isolated!==isolated) {
      container.mask=null;
      this.inverse=this.boundary.inverse;
      this.isolated=isolated;
      // MaskEffectManager accepts an existing effect; 8.18's Mask alias omits it.
      const mask=isolated?new AlphaMask({mask:graphics}) as unknown as Container:graphics;
      container.setMask({mask,inverse:this.inverse});
    }
  }

  destroy(container:Container):void {
    container.mask=null;
    this.graphics?.destroy();this.graphics=null;
  }
}
