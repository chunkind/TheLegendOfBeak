namespace Beak.World
{
    // C++ 서버(Types.h의 패킷 번호)와 같은 값이다. 한쪽을 바꾸면 양쪽을 함께 바꾼다.
    // 클라이언트가 보내는 번호: DebugWorld, WorldCommand, Hello, Position, Strike, Fish, Talk, Bed, Bag
    // 클라이언트가 받는 번호: World, Combat, Admission, Environment, Talk, Bed, Bag, Correction
    internal static class WireId
    {
        public const int DebugWorld = 38, WorldCommand = 43;
        public const int Hello = 60, Position = 61, Strike = 62, World = 63, Combat = 64, Admission = 65;
        public const int Fish = 66, Environment = 67, Talk = 68, Bed = 69, Bag = 70, Correction = 71;
    }
}
