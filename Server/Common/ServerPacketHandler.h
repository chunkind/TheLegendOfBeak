#pragma once

class Player;
class GameWorld;

class ServerPacketHandler
{
public:
	static void HandlePacket(GameSessionRef session, BYTE* buffer, int32 len);

	// 받기
	static void Handle_C_ResidentTalk(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_Move(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_Attack(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_Attack_Arrow(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_ObjectWeaponChange(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_Buy(GameSessionRef session, BYTE* buffer, int32 len);
	static void Handle_C_UseItem(GameSessionRef session, BYTE* buffer, int32 len);

	// 보내기
	static SendBufferRef Make_S_EnterGame();
	static SendBufferRef Make_S_MyPlayer(GameWorld& world, const Player& player, bool revived, uint32 experienceLost);
	static SendBufferRef Make_S_AddObject(const Protocol::S_AddObject& pkt);
	static SendBufferRef Make_S_RemoveObject(const Protocol::S_RemoveObject& pkt);
	static SendBufferRef Make_S_Move(const Protocol::ObjectInfo& info);
	static SendBufferRef Make_S_Attack(const Protocol::ObjectInfo& info, bool monsterHit);
	static SendBufferRef Make_S_Attack_Arrow(const Protocol::S_Attack_Arrow& info);
	static SendBufferRef Make_S_Buy(bool success, Protocol::ITEM_TYPE itemType, const Player& player, int32 salePrice);
	static SendBufferRef Make_S_UseItem(bool success, Protocol::ITEM_TYPE itemType, const Player& player);

	template<typename T>
	static SendBufferRef MakeSendBuffer(T& pkt, uint16 pktId)
	{
		const uint16 dataSize = static_cast<uint16>(pkt.ByteSizeLong());
		const uint16 packetSize = dataSize + sizeof(PacketHeader);

		SendBufferRef sendBuffer = make_shared<SendBuffer>(packetSize);
		PacketHeader* header = reinterpret_cast<PacketHeader*>(sendBuffer->Buffer());
		header->size = packetSize;
		header->id = pktId;
		
		bool serializeResult = pkt.SerializeToArray(&header[1], dataSize);
		assert(serializeResult);
		sendBuffer->Close(packetSize);

		return sendBuffer;
	}
};