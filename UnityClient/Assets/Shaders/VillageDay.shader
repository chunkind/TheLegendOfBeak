Shader "Beak/VillageDay"
{
    Properties
    {
        _MainTex ("Sprite", 2D) = "white" {}
        _LightMask ("Lights", 2D) = "black" {}
        _Multiply ("Multiply", Vector) = (1,1,1,1)
        _Lift ("Lift", Vector) = (0,0,0,0)
        _Lamps ("Lamps", Float) = 0
        _Seed ("Delay", Float) = 0
        _Bank ("Season", Float) = -1
        _Roof ("Seasonal roof", 2D) = "white" {}
    }
    SubShader
    {
        Tags { "Queue"="Transparent" "RenderType"="Transparent" "RenderPipeline"="UniversalPipeline" }
        Blend SrcAlpha OneMinusSrcAlpha, One OneMinusSrcAlpha
        Cull Off
        ZWrite Off
        Pass
        {
            HLSLPROGRAM
            #include "Packages/com.unity.render-pipelines.universal/Shaders/2D/Include/Core2D.hlsl"
            #include "Packages/com.unity.render-pipelines.core/ShaderLibrary/Color.hlsl"
            #pragma vertex Vert
            #pragma fragment Frag
            #pragma multi_compile_local _ _LIT_WINDOWS
            #pragma multi_compile_local _ _SEASON_FLOOR _SEASON_ROOF
            struct Attributes
            {
                COMMON_2D_INPUTS
                half4 color : COLOR;
            };
            struct Varyings
            {
                COMMON_2D_OUTPUTS
                half4 color : COLOR;
            };
            #include "Packages/com.unity.render-pipelines.universal/Shaders/2D/Include/2DCommon.hlsl"
            TEXTURE2D(_LightMask);
            SAMPLER(sampler_LightMask);
            TEXTURE2D(_Roof);
            SAMPLER(sampler_Roof);
            CBUFFER_START(UnityPerMaterial)
                float4 _Multiply, _Lift;
                float _Lamps, _Seed, _Bank;
            CBUFFER_END
            Varyings Vert(Attributes input)
            {
                SetUpSpriteInstanceProperties();
                input.positionOS = UnityFlipSprite(input.positionOS, unity_SpriteProps.xy);
                Varyings o = CommonUnlitVertex(input);
                o.color = input.color * unity_SpriteColor;
                return o;
            }
            // PC판 바닥 팔레트는 색상당 5비트로 구간을 나눈다. 건물과 인물은 이 변환을 거치지 않는다.
            float3 Ground(float3 rgb)
            {
                if (_Bank < 0) return rgb;
                float3 v = floor(rgb * 255 / 8) * 8 + 4;
                float r = v.r, g = v.g, b = v.b;
                float l = floor((2*r + 5*g + b) / 8);
                bool grass = g > b + 16 && g >= r - 8;
                bool road = r > b + 38 && r >= g && g >= b + 12;
                bool paved = r >= g && g >= b && r - b <= 40 && l > 109;
                float3 result = rgb * 255;
                if (_Bank == 2 && (grass || road || paved || (g > r + 12 && g > b)))
                {
                    l += grass ? 10 : 0;
                    result = l < 66 ? float3(104,125,149) : l < 92 ? float3(144,171,197) :
                        l < 111 ? float3(165,189,212) : l < 128 ? float3(184,205,222) :
                        l < 143 ? float3(198,215,232) : l < 157 ? float3(213,225,237) :
                        l < 177 ? float3(225,234,242) : l < 193 ? float3(230,237,243) :
                        l < 204 ? float3(240,244,246) : float3(248,250,249);
                    if (!grass && r-b<=40 && r-b>=8 && l<185 && g<=r)
                        result = l<125 ? float3(101,114,135) : l<147 ? float3(118,125,145) : float3(154,161,173);
                    if (road && l>=166) result = l<182 ? float3(209,219,229) : l<196 ? float3(225,231,238) :
                        l<204 ? float3(232,237,243) : float3(239,243,246);
                }
                else if (grass && _Bank == 1)
                    result = l<73 ? float3(81,70,53) : l<92 ? float3(120,97,61) : l<110 ? float3(146,116,70) :
                        l<125 ? float3(167,135,76) : l<138 ? float3(179,151,70) : l<151 ? float3(199,165,77) :
                        l<166 ? float3(215,182,85) : l<184 ? float3(229,190,99) : float3(255,213,123);
                else if (grass && _Bank == 0)
                    result = l<94 ? float3(76,128,61) : l<110 ? float3(105,135,59) : l<124 ? float3(121,167,63) :
                        l<140 ? float3(146,181,78) : l<155 ? float3(159,200,92) : l<166 ? float3(179,207,100) :
                        l<182 ? float3(197,217,108) : float3(218,230,128);
                return result / 255;
            }
            half4 Frag(Varyings input) : SV_Target
            {
                half4 c = CommonUnlitFragment(input, input.color);
                // 원본 색상표는 sRGB 기준이다. 투명한 창과 스프라이트 경계는 그대로 둔다.
                #if defined(_SEASON_ROOF)
                    if (_Bank >= 0)
                        c.rgb = SAMPLE_TEXTURE2D(_Roof, sampler_Roof, float2(input.uv.x,(input.uv.y+2-_Bank)/3)).rgb;
                #endif
                #if !defined(UNITY_COLORSPACE_GAMMA)
                    c.rgb = LinearToSRGB(c.rgb);
                #endif
                #if defined(_SEASON_FLOOR)
                    c.rgb = Ground(c.rgb);
                #endif
                c.rgb = saturate(c.rgb * _Multiply.rgb + _Lift.rgb);
                #if !defined(UNITY_COLORSPACE_GAMMA)
                    c.rgb = SRGBToLinear(c.rgb);
                #endif
                #if defined(_LIT_WINDOWS)
                    half4 lamp = SAMPLE_TEXTURE2D(_LightMask, sampler_LightMask, input.uv);
                    c.rgb = lerp(c.rgb, lamp.rgb, lamp.a * saturate((_Lamps - _Seed) * 3));
                #endif
                return c;
            }
            ENDHLSL
        }
    }
}
