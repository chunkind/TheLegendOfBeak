#pragma once
#include "../Common/Equipment.h"
#include <array>
#include <string>

namespace PlayerArt
{
	using Character = Protocol::PlayerCharacter;
	inline constexpr Character Characters[]{ Protocol::CHARACTER_HARI, Protocol::CHARACTER_WOODI };

	// The title selection is local. Every spawned player uses their own server snapshot.
	inline Character selected = Protocol::CHARACTER_WOODI;
	inline Character Selected() { return selected; }
	inline void Select(Character value) { selected = value; }

	struct GearCard
	{
		Protocol::GearItem item;
		const wchar_t* name;
		const wchar_t* icon;
	};

	inline constexpr int ClothesStart = 4;
	using Wardrobe = std::array<GearCard, 10>;
	struct Hero
	{
		const wchar_t* name;
		const wchar_t* key;
		const wchar_t* filePrefix;
		const wchar_t* clothes;
		const wchar_t* icons;
		Wardrobe gear;

		std::wstring Key(const wchar_t* part) const { return std::wstring(key) + part; }
		std::wstring Sheet(const wchar_t* part) const { return std::wstring(filePrefix) + part + L"_a.bmp"; }
		int GearIndex(Protocol::GearItem item) const
		{
			for (int i = 0; i < std::ssize(gear); ++i)
				if (gear[i].item == item) return i;
			return -1;
		}
	};

	// Order follows each character's own sprite rows and icon columns.
	// Item IDs and bonuses stay the same when switching character on an existing profile.
	inline constexpr GearCard Gloves{ Protocol::GEAR_GLOVES, L"권투 장갑", L"GearGloves" };
	inline constexpr GearCard Bow{ Protocol::GEAR_BOW, L"나무 활", L"GearBow" };
	inline constexpr GearCard Vest{ Protocol::GEAR_DENIM, L"청조끼", L"GearDenim" };
	inline constexpr GearCard Catcher{ Protocol::GEAR_CATCHER, L"포수 보호대", L"GearCatcher" };
	inline constexpr Hero Woodi{
		L"우디", L"Woodi", L"Sprite\\Player\\Woodi\\woodi_", L"clothes", L"Sprite\\UI\\Equipment\\ui_woodi_clothes_a.bmp",
		{ Gloves, Bow, Vest, Catcher,
			{ Protocol::GEAR_PARKA, L"청춘 야구점퍼", L"WoodiVarsity" },
			{ Protocol::GEAR_WINDBREAKER, L"빨간 체크 셔츠", L"WoodiPlaid" },
			{ Protocol::GEAR_SWEATSHIRT, L"초록 체육복", L"WoodiGym" },
			{ Protocol::GEAR_JEANS, L"롤업 청바지", L"WoodiJeans" },
			{ Protocol::GEAR_QUILTED_PANTS, L"카고 바지", L"WoodiCargo" },
			{ Protocol::GEAR_TRACK_PANTS, L"줄무늬 운동바지", L"WoodiTracks" } }
	};
	inline constexpr Hero Hari{
		L"하리", L"Hari", L"Sprite\\Player\\Hari\\hari_", L"seasons", L"Sprite\\UI\\Equipment\\ui_clothes_a.bmp",
		{ Gloves, Bow, Vest, Catcher,
			{ Protocol::GEAR_WINDBREAKER, L"민트 바람막이", L"HariJacket" },
			{ Protocol::GEAR_SWEATSHIRT, L"노랑 맨투맨", L"HariSweatshirt" },
			{ Protocol::GEAR_PARKA, L"빨간 패딩", L"HariParka" },
			{ Protocol::GEAR_JEANS, L"청바지", L"HariJeans" },
			{ Protocol::GEAR_TRACK_PANTS, L"체육복 바지", L"HariTracks" },
			{ Protocol::GEAR_QUILTED_PANTS, L"누빔 바지", L"HariQuilted" } }
	};

	constexpr const Hero& For(Character value) { return value == Protocol::CHARACTER_HARI ? Hari : Woodi; }
	constexpr const wchar_t* Name(Character value) { return For(value).name; }
}
