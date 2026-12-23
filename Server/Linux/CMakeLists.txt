cmake_minimum_required(VERSION 3.20)
project(BeakServer LANGUAGES CXX)
find_package(Protobuf 3.21 REQUIRED)
add_executable(beak-server
    Server.cpp Session.cpp SaveFile.cpp
    ../../Common/VillageMap.cpp ../../ServerCore/SendBuffer.cpp ../../ServerCore/BufferReader.cpp
    ../Common/Enum.pb.cc ../Common/Protocol.pb.cc ../Common/Struct.pb.cc
    ../Common/Aquarium.cpp ../Common/CharacterStore.cpp ../Common/EventTrigger.cpp ../Common/Fishing.cpp
    ../Common/GameObject.cpp ../Common/GameRoom.cpp ../Common/GameSession.cpp ../Common/GameSessionManager.cpp
    ../Common/GameWorld.cpp ../Common/Monster.cpp ../Common/Player.cpp ../Common/Residents.cpp
    ../Common/ServerPacketHandler.cpp ../Common/SkillProgress.cpp ../Common/Tilemap.cpp ../Common/UnityBridge.cpp
    ../Common/WorldWeather.cpp)
target_compile_features(beak-server PRIVATE cxx_std_20)
target_compile_definitions(beak-server PRIVATE BEAK_SERVER)
target_include_directories(beak-server PRIVATE . ../Common ../../ServerCore)
target_link_libraries(beak-server PRIVATE protobuf::libprotobuf)
target_precompile_headers(beak-server PRIVATE ../Common/pch.h)
