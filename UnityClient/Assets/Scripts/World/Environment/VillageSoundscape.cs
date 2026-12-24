using UnityEngine;

namespace Beak.World
{
    internal sealed class VillageSoundscape
    {
        readonly Layer music = new(4f, .17f);
        readonly Layer nature = new(2f, .07f);

        internal void Update(GameObject owner, VillageClimate sky, float hour, bool outside,
            bool musicEnabled, bool effectsEnabled, float delta)
        {
            bool night = VillageClock.IsNight(hour);
            string theme = sky.season switch
            {
                Season.Spring => night ? "SpringNight" : "SpringDay",
                Season.Summer => night ? "SummerNight" : "SummerDay",
                Season.Autumn => night ? "AutumnNight" : "AutumnDay",
                _ => night ? "WinterNight" : "WinterDay"
            };
            bool rain = sky.weather is Weather.Rain or Weather.Storm;
            string ambient = sky.season switch
            {
                Season.Spring => night ? "Wind" : "Birds",
                Season.Summer => night ? "Crickets" : "Cicadas",
                Season.Autumn => "Leaves",
                _ => "Wind"
            };

            // 문을 드나들거나 비가 와도 같은 곡은 처음부터 다시 틀지 않는다.
            float volume = (outside ? .42f : .29f) * (rain ? .7f : 1f);
            music.Play(owner, theme, musicEnabled ? volume : 0, delta);
            float level = night ? .075f : .105f;
            nature.Play(owner, ambient, outside && effectsEnabled && !rain ? level : 0, delta);
        }

        internal void Dispose()
        {
            music.Dispose();
            nature.Dispose();
        }

        sealed class Layer
        {
            readonly float seconds, speed;
            readonly AudioSource[] sources = new AudioSource[2];
            readonly string[] names = new string[2];
            float mix, gain;

            internal Layer(float seconds, float speed)
            {
                this.seconds = seconds;
                this.speed = speed;
            }

            internal void Play(GameObject owner, string name, float volume, float delta)
            {
                gain = Mathf.MoveTowards(gain, volume, delta * speed);
                if (gain == 0)
                {
                    Stop(0);
                    Stop(1);
                    mix = 0;
                    return;
                }

                int target = names[0] == name ? 0 : names[1] == name ? 1 : -1;
                if (target < 0)
                {
                    // 전환 중 세 번째 곡을 요청하면 작은 쪽을 먼저 무음으로 만들어 끊김을 피한다.
                    if (mix > 0 && mix < 1)
                    {
                        mix = Mathf.MoveTowards(mix, mix < .5f ? 0 : 1, delta * 2);
                        Apply();
                        return;
                    }
                    target = mix == 0 ? 1 : 0;
                    if (names[0] == null && names[1] == null)
                    {
                        target = 0;
                        mix = 0;
                    }
                    var clip = Resources.Load<AudioClip>("VillageAudio/" + name);
                    if (!clip) return;
                    if (!sources[target])
                    {
                        var created = owner.AddComponent<AudioSource>();
                        created.playOnAwake = false;
                        created.loop = true;
                        created.spatialBlend = 0;
                        sources[target] = created;
                    }
                    var source = sources[target];
                    names[target] = name;
                    source.volume = 0;
                    source.clip = clip;
                    source.Play();
                }
                mix = Mathf.MoveTowards(mix, target, delta / seconds);
                Apply();
            }

            void Apply()
            {
                // 두 곡이 겹치는 중간 지점에서 체감 음량이 꺼지지 않도록 한다.
                if (mix == 1) Stop(0);
                else if (sources[0]) sources[0].volume = gain * Mathf.Cos(mix * Mathf.PI * .5f);
                if (mix == 0) Stop(1);
                else if (sources[1]) sources[1].volume = gain * Mathf.Sin(mix * Mathf.PI * .5f);
            }

            void Stop(int index)
            {
                if (names[index] == null) return;
                names[index] = null;
                sources[index].Stop();
                sources[index].clip = null;
            }

            internal void Dispose()
            {
                foreach (var source in sources)
                    if (source) Object.Destroy(source);
            }
        }
    }
}
