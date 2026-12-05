Shader "Hidden/Cane/Panel" {
    Properties {
        _MainTex ("Texture", 2D) = "white" {}
        _Pma ("Premultiplied texture", Float) = 0
        _Sampling ("Sampling", Vector) = (0,0,-1,0)
        _SrcBlend ("Source blend", Float) = 1
        _DstBlend ("Destination blend", Float) = 10
        _DstBlendAlpha ("Destination alpha blend", Float) = 10
    }
    SubShader {
        Cull Off ZWrite Off ZTest Always
        Pass {
            Blend [_SrcBlend] [_DstBlend], One [_DstBlendAlpha]
            CGPROGRAM
            #pragma target 3.5
            #pragma vertex PanelVertex
            #pragma fragment PanelFragment
            #pragma multi_compile_local _ CANE_SAMPLE_CONTROL
            #include "UnityCG.cginc"
            #include "Packages/com.cane.unity/Runtime/Resources/Cane/Color.hlsl"
            sampler2D _MainTex;
            float4 _MainTex_TexelSize, _Sampling;
            float4x4 _CanePanelProjection;
            float _Pma;
            #include "Packages/com.cane.unity/Runtime/Resources/Cane/Sampling.hlsl"

            struct Vertex { float4 position : POSITION; float4 light : COLOR; float2 uv : TEXCOORD0; float3 dark : TEXCOORD1; };
            struct Varyings { float4 position : SV_POSITION; float4 light : COLOR; float2 uv : TEXCOORD0; float3 dark : TEXCOORD1; };
            Varyings PanelVertex(Vertex v) {
                Varyings o;
                o.position = mul(_CanePanelProjection, v.position);
                o.uv = v.uv; o.light = v.light; o.dark = v.dark;
                #ifndef UNITY_COLORSPACE_GAMMA
                o.light.rgb = CaneToLinear(o.light.rgb); o.dark = CaneToLinear(o.dark);
                #endif
                return o;
            }
            float4 PanelFragment(Varyings input) : SV_Target {
                float4 sample = CaneSample(input.uv);
                float3 rgb = _Pma == 0 ? sample.rgb : sample.a > .000001 ? sample.rgb / sample.a : 0;
                float alpha = saturate(sample.a * input.light.a);
                return float4(saturate(input.dark + (input.light.rgb - input.dark) * rgb) * alpha, alpha);
            }
            ENDCG
        }
        Pass {
            CGPROGRAM
            #pragma vertex vert_img
            #pragma fragment StraightAlpha
            #include "UnityCG.cginc"
            sampler2D _MainTex;
            float4 StraightAlpha(v2f_img input) : SV_Target {
                float4 color = tex2D(_MainTex, input.uv);
                if (color.a > 0) color.rgb /= color.a;
                return color;
            }
            ENDCG
        }
    }
}
