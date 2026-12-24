using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    // 빗방울마다 오브젝트를 만들지 않고 화면 주변의 입자만 한 메시로 그린다.
    internal sealed class VillagePrecipitation
    {
        readonly Mesh mesh = new Mesh { name = "Village weather" };
        readonly MeshRenderer layer;
        readonly Material material;
        readonly List<Vector3> points = new(8192);
        readonly List<Color32> colors = new(8192);
        readonly List<int> triangles = new(12288);

        public VillagePrecipitation(Transform camera)
        {
            var obj = new GameObject("Weather");
            obj.transform.SetParent(camera, false);
            obj.transform.localPosition = Vector3.forward * 5;
            obj.transform.localScale = new Vector3(1,-1,1) / VillageMap.PixelsPerCell;
            mesh.MarkDynamic();
            obj.AddComponent<MeshFilter>().sharedMesh = mesh;
            layer = obj.AddComponent<MeshRenderer>();
            material = new Material(Resources.Load<Shader>("VillageWeather"));
            layer.sharedMaterial = material;
        }

        public void Draw(VillageCamera camera, VillageClimate climate)
        {
            int id = camera.map.mapId;
            bool window = id == VillageMap.RoofRoom;
            bool autumn = climate.season == Season.Autumn;
            bool drift = autumn || climate.season == Season.Spring;
            bool outside = id is VillageMap.Street or VillageMap.NeutiVillage or VillageMap.Forest or VillageMap.Rooftop;
            layer.enabled = (outside || window) && (drift || climate.strength > 0);
            if (!layer.enabled) return;
            // 28000번 실내 그룹 뒤에서만 그려 창틀과 벽으로 강수를 가린다.
            layer.sortingOrder = window ? 27500 : 30500;
            points.Clear();
            colors.Clear();
            triangles.Clear();
            var center = Vector2Int.RoundToInt((Vector2)camera.transform.position * VillageMap.PixelsPerCell);
            center.y = -center.y;
            int w = Mathf.CeilToInt(camera.ViewSize.x / 2), h = Mathf.CeilToInt(camera.ViewSize.y / 2);
            bool snow = climate.weather == Weather.Snow;
            bool storm = climate.weather == Weather.Storm;
            if (drift || snow) Scatter(center, w, h, snow ? 34 : autumn ? 103 : 94, snow ? climate.strength : 1, snow, autumn, false, false);
            if (climate.weather is Weather.Rain or Weather.Storm)
                Scatter(center, w, h, storm ? 23 : 38, climate.strength, false, false, true, storm);
            if (storm && !window && climate.strike != 0)
            {
                long age = climate.time - climate.strike;
                if (age >= 0 && age < 320) Bolt((uint)climate.strike, w, h, age);
            }
            mesh.Clear();
            mesh.SetVertices(points);
            mesh.SetColors(colors);
            mesh.SetTriangles(triangles, 0);
        }

        void Scatter(Vector2Int center, int w, int h, int size, float density, bool snow, bool autumn, bool rain, bool storm)
        {
            // 월드 좌표에 고정된 격자마다 시작 시점과 낙하 속도를 다르게 해 카메라 이동에 따라 입자가 밀리지 않게 한다.
            long now = (long)(Time.timeAsDouble * 1000);
            for (int row = (center.y-h)/size-2; row <= (center.y+h+180)/size+2; row++)
            for (int col = (center.x-w-110)/size-2; col <= (center.x+w+110)/size+2; col++)
            {
                uint seed = VillageClimate.Mix(unchecked((uint)(col*379 + row*7907)));
                int duration = rain ? (storm ? 170 : 245) + (int)(seed%80) : (snow ? 2700 : 3800) + (int)(seed%2200);
                long t = now + seed % 9000;
                float age = (t % duration) / (float)duration;
                uint cycle = VillageClimate.Mix(unchecked(seed + (uint)(t/duration)));
                int y = row*size + (int)((cycle>>16)%size) - center.y - (int)((1-age)*174);
                if (y < -h-24 || y > h+8) continue;
                float wind = rain ? 0 : Mathf.Sin(age*8 + (seed & 63));
                int x = col*size + (int)(cycle%size) - center.x +
                    (int)(rain ? (1-age)*(storm ? 66 : 32) : age*50 + wind*(snow ? 8 : 23));
                if (x < -w-12 || x > w+12) continue;
                float a = density * Mathf.Min(1, Mathf.Min(age, 1-age)*9);
                if (rain)
                {
                    int length = (storm ? 13 : 7) + (int)(seed%7);
                    Quad(x,y,1,length,0xc8e4ff,a*(storm ? .64f : .5f),storm ? -6 : -2);
                    if (age > .85f) Quad(x-3,y+length,5,1,0xcdeaff,a*.65f);
                }
                else if (snow)
                {
                    int n = (seed & 3)==0 ? 3 : (seed & 1)==0 ? 1 : 2;
                    if (n>1) Quad(x,y+1,n,n,0x93adc8,a*.56f);
                    Quad(x,y,n,n,0xffffff,a*.95f);
                    if (n==3) Quad(x-1,y+1,5,1,0xe0efff,a*.72f);
                }
                else
                {
                    int tilt = wind > 0 ? 1 : -1;
                    int tint = autumn ? ((seed&1)==0 ? 0xea6534 : 0xffac2f) : 0xffa7c3;
                    int width = Mathf.Abs(wind)>.35f ? 4 : 2;
                    Quad(x-1,y+1,width,2,autumn ? 0x973c27 : 0xc9617c,a*.86f);
                    Quad(x-1,y,width,2,tint,a);
                    Quad(x+tilt,y-1,2,2,autumn ? 0xffda86 : 0xfff6f1,a);
                    if (width==4) Quad(x+tilt*2,y-1,1,2,tint,a);
                }
            }
        }

        void Bolt(uint seed, int w, int h, long age)
        {
            float a = Mathf.Clamp01(1-age/320f);
            int x=(int)(seed%(uint)w)-w/2, y=-h;
            for (int i=0;i<19;i++)
            {
                seed=VillageClimate.Mix(seed+1);
                int dx=(int)(seed%47)-23, dy=h/17+2;
                Quad(x-3,y,8,dy,0x9bafff,.42f*a,dx);
                Quad(x,y,2,dy,0xffffff,a,dx);
                if (i%4==1)
                {
                    int side=dx>0 ? -1 : 1;
                    Quad(x,y,1,dy,0xe1edff,a,side*26);
                    Quad(x+side*26,y+dy,1,dy,0xd1daff,a*.8f,side*8);
                }
                x+=dx; y+=dy;
            }
        }

        void Quad(int x,int y,int w,int h,int rgb,float opacity,int dx=0)
        {
            int i=points.Count;
            if (i>=65528) return;
            points.Add(new Vector3(x,y)); points.Add(new Vector3(x+w,y));
            points.Add(new Vector3(x+w+dx,y+h)); points.Add(new Vector3(x+dx,y+h));
            var color = new Color32((byte)(rgb>>16),(byte)(rgb>>8),(byte)rgb,(byte)(opacity*255));
            for (int n=0;n<4;n++) colors.Add(color);
            triangles.Add(i); triangles.Add(i+1); triangles.Add(i+2);
            triangles.Add(i); triangles.Add(i+2); triangles.Add(i+3);
        }

        public void Dispose()
        {
            Object.Destroy(mesh);
            Object.Destroy(material);
            if (layer) Object.Destroy(layer.gameObject);
        }
    }
}
