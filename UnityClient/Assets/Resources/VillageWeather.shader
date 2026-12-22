Shader "Beak/VillageWeather"
{
    SubShader
    {
        Tags { "Queue"="Transparent" "RenderType"="Transparent" "RenderPipeline"="UniversalPipeline" }
        Blend SrcAlpha OneMinusSrcAlpha
        Cull Off
        ZWrite Off
        Pass
        {
            HLSLPROGRAM
            #pragma vertex Vert
            #pragma fragment Frag
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
            #include "Packages/com.unity.render-pipelines.core/ShaderLibrary/Color.hlsl"
            struct Vertex { float3 pos : POSITION; half4 color : COLOR; };
            struct Pixel { float4 pos : SV_POSITION; half4 color : COLOR; };
            Pixel Vert(Vertex v)
            {
                Pixel o;
                o.pos = TransformObjectToHClip(v.pos);
                o.color = v.color;
                #if !defined(UNITY_COLORSPACE_GAMMA)
                    o.color.rgb = SRGBToLinear(o.color.rgb);
                #endif
                return o;
            }
            half4 Frag(Pixel p) : SV_Target { return p.color; }
            ENDHLSL
        }
    }
}
