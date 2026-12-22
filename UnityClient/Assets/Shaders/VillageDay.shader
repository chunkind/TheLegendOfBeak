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
        _WaterSun ("Sun on water", Float) = 0
        _WaterMask ("Water", 2D) = "black" {}
        _WaterGrid ("Map grid", Vector) = (0,0,0,0)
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
                #if defined(_SEASON_FLOOR)
                    float2 cell : TEXCOORD4;
                #endif
                half4 color : COLOR;
            };
            #include "Packages/com.unity.render-pipelines.universal/Shaders/2D/Include/2DCommon.hlsl"
            TEXTURE2D(_LightMask);
            SAMPLER(sampler_LightMask);
            TEXTURE2D(_WaterMask);
            SAMPLER(sampler_WaterMask);
            TEXTURE2D(_Roof);
            SAMPLER(sampler_Roof);
            CBUFFER_START(UnityPerMaterial)
                float4 _Multiply, _Lift, _WaterGrid;
                float _Lamps, _Seed, _Bank, _WaterSun;
            CBUFFER_END
            Varyings Vert(Attributes input)
            {
                SetUpSpriteInstanceProperties();
                input.positionOS = UnityFlipSprite(input.positionOS, unity_SpriteProps.xy);
                Varyings o = CommonUnlitVertex(input);
                o.color = input.color * unity_SpriteColor;
                #if defined(_SEASON_FLOOR)
                    o.cell = (TransformObjectToWorld(input.positionOS.xyz).xy - _WaterGrid.xy) * float2(1,-1);
                #endif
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
            // 마스크 가장자리의 돌과 다리에는 윤슬이나 얼음이 덮이지 않게 PC판 물색을 구분한다.
            bool WaterColor(float3 v)
            {
                bool foam = all(v == float3(123,202,189)) || all(v == float3(173,221,197)) ||
                            all(v == float3(226,244,203)) || all(v == float3(255,251,214));
                return foam || (v.g > v.r + 24 && v.b > v.r + 25 && abs(v.g-v.b) < 32);
            }

            // 지도의 픽셀 좌표로 잔물결의 중심을 정한다. 줄마다 위치를 엇갈리게 해 격자가 드러나지 않게 한다.
            float3 Shimmer(float3 rgb, float2 cell)
            {
                float2 pixel = floor(cell * 32);
                float row = floor(pixel.y / 26);
                pixel.x += floor(frac(row * .618034) * 40);
                float2 group = floor(pixel / float2(40,26));
                float3 seed = frac(group.xyx * float3(.1031,.1030,.0973));
                seed += dot(seed, seed.yzx + 33.33);
                float3 randoms = frac((seed.xxy + seed.yzz) * seed.zyx);
                float2 p = pixel - group * float2(40,26) - floor(float2(14,7) + randoms.xy * 12);
                if (abs(p.y) > 5) return rgb;

                // PC판처럼 여덟 단계로 너비를 바꾸고, 일부 물결의 정점에만 짧은 금빛 반사를 넣는다.
                bool faint = randoms.z < .4;
                float speed = (faint ? .30 : .48) + frac(randoms.x * 17) * .34;
                float t = frac(_Time.y * speed + randoms.y);
                float glow = 1 - abs(2*t - 1);
                glow = glow * glow * (3 - 2*glow);
                p -= round(float2(3 * sin(6.2831853*t), -2 * glow));
                float frame = floor(8*t);
                float r = 1 + 2 * min(frame, 8-frame);
                float x = abs(p.x);
                float alpha = _WaterSun * glow;
                if (!faint) alpha *= glow;
                if (randoms.z >= .8 && r >= 7)
                {
                    float h = r == 9 ? 3 : 1;
                    if ((p.x == 0 && abs(p.y) <= h) || (p.y == 0 && x <= h+1))
                        return lerp(rgb, float3(255,246,227)/255, alpha);
                }
                if (p.y == 0 && x < r)
                    return lerp(rgb, float3(151,239,235)/255, alpha * (faint ? .42 : .69));
                if (p.y == -1 && x <= floor(r*.5))
                    return lerp(rgb, float3(221,255,243)/255, alpha * (faint ? .30 : .86));
                if (r >= 5 && p.y == 3 && abs(p.x + frame - 4) < r*.5)
                    return lerp(rgb, float3(151,240,233)/255, alpha * .56);
                return rgb;
            }

            float3 Ice(float3 v, float2 cell)
            {
                float3 ice = v.g < 105 ? float3(145,184,209) : v.g < 150 ? float3(168,207,225) :
                             v.g < 190 ? float3(181,217,232) : float3(204,231,239);
                float2 pixel = floor(cell * 32);
                float2 group = floor(pixel / 64);
                float seed = frac(dot(group, float2(.38197,.72361)));
                float2 p = pixel - group * 64 - floor(float2(12 + seed*24, 16 + frac(seed*9)*24));
                if (seed < .42 && p.x >= 0 && p.x < 23)
                {
                    float y = floor(-p.x*.5 + clamp(p.x-8,0,5));
                    if (p.y == y || (p.x > 8 && p.x < 15 && p.y == p.x-12))
                        ice = float3(222,241,246);
                }
                if (seed > .68 && (all(p == 0) || all(p == float2(3,-2)))) ice = float3(238,249,252);
                return ice / 255;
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
                    if (_Bank == 2 || _WaterSun > 0)
                    {
                        float2 maskUV = input.cell * abs(_WaterGrid.zw);
                        float3 v = round(c.rgb * 255);
                        if (SAMPLE_TEXTURE2D(_WaterMask, sampler_WaterMask, maskUV).r > .5 && WaterColor(v))
                            c.rgb = _Bank == 2 ? Ice(v, input.cell) : Shimmer(c.rgb, input.cell);
                        else
                            c.rgb = Ground(c.rgb);
                    }
                    else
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
