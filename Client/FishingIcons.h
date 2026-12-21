#pragma once

#include "Enum.pb.h"

namespace FishingIcons
{
	// Each icon is drawn once at its native size. The darker upper edges and pale
	// bellies stay legible on both the paper price list and the inventory cells.
	struct Icon
	{
		Protocol::ITEM_TYPE type;
		uint32 tones[7]; // Opaque ARGB, Neuti95 palette. Dots are transparent.
		char rows[28][29];
	};

	constexpr Icon Art[] = {
		{ Protocol::ITEM_TYPE_ROD,
			{ 0xff261f29, 0xff84503e, 0xffce975d, 0xffffd57b, 0xff36566c, 0xffed6550, 0xfffff6e3 }, {
				"......................11111.",
				"...................111433651",
				".................11433611115",
				"...............11433111....5",
				".............1163311.......5",
				"............143611.........5",
				"...........14311...........5",
				"..........1431.............5",
				".........1431..............5",
				"........1431..............15",
				".......1661..............161",
				".......131..............1661",
				"......1431.............17661",
				".....1431..............16661",
				"....1431...............17771",
				"....131................17771",
				"...1661.................151.",
				"..1321...................1..",
				"..122111.................5..",
				".13214551................5..",
				".12215751.............5..5..",
				"132155511.............55.5..",
				"1221111...............5..5..",
				"131....................55...",
				"11.........................."
			}
		},
		{ Protocol::ITEM_TYPE_CRUCIAN,
			{ 0xff261f29, 0xff503338, 0xffae7855, 0xffe8bc7a, 0xffffedb5, 0xffce975d, 0xfffff6e3 }, {
				".........11111..............",
				"........13666311............",
				".......13636363311..........",
				"......1122222222211......111",
				"....1133444333333211...11331",
				"...134455443443433321113631.",
				"..144544434334334433323661..",
				".144114344444444444432361...",
				"1445174445444545444442331...",
				"14445523441444444443323661..",
				".12555525663154443321113631.",
				"..155555526631543311...11331",
				"...113555533665311.......111",
				".....11233333111............",
				".......113311...............",
				".........111................"
			}
		},
		{ Protocol::ITEM_TYPE_CARP,
			{ 0xff261f29, 0xff84503e, 0xffd47c55, 0xffe5ab59, 0xffffedb5, 0xffb74332, 0xfffff6e3 }, {
				"............111.............",
				"..........1163611...........",
				"........11636636611......111",
				"......11222222222211...11661",
				"....11344544333333321116331.",
				"...13455443434434333226361..",
				"..14444444444344443443361...",
				".144114432444444444444621...",
				"1444174442444544544433361...",
				"13355554422333145443226661..",
				".1255555543666314321.113361.",
				".151153555526633211....11661",
				"1..1..11122333111........111",
				"...1.....1631...............",
				"..........11................"
			}
		},
		{ Protocol::ITEM_TYPE_CATFISH,
			{ 0xff261f29, 0xff2c354b, 0xff36566c, 0xff4b8097, 0xff92b3a3, 0xff285964, 0xfffff6e3 }, {
				".............11.............",
				"............1441............",
				"......111111133111.......11.",
				"....11334444433222111..11331",
				"...134444333333333332113431.",
				"11133473333323333333323331..",
				"...1111333233333332333331...",
				"..13371133333333333333331...",
				"11333333322333444444443331..",
				"1.1222223222334455555113431.",
				".11555555556332166661..1131.",
				"1..11115555563331111.....11.",
				"1.1....111112661............",
				".1..........111............."
			}
		},
		{ Protocol::ITEM_TYPE_SMELT,
			{ 0xff261f29, 0xff36566c, 0xff378cb2, 0xff86c4c6, 0xffd0dcca, 0xff4eacaa, 0xfffff6e3 }, {
				".............11.............",
				"............1461.........111",
				"..........1146631......11631",
				"......111122222221111.14631.",
				"....1134444444443333314631..",
				"..11444433333333333332631...",
				".14411444444444444444421....",
				"1444174477777777777744231...",
				".1255555554445555555224631..",
				"...11555553345551111..14631.",
				".....11111123111.......11631",
				"...........11............111"
			}
		},
		{ Protocol::ITEM_TYPE_MANDARIN,
			{ 0xff261f29, 0xff1f453f, 0xff69873b, 0xffa8c356, 0xffffd57b, 0xffe86d3b, 0xfffff6e3 }, {
				"..........1..1..1...........",
				".........141141141..........",
				"........143343343311........",
				".......1322222222221.....11.",
				".....1124454343333321..11361",
				"....134533334423423321134361",
				"..1144444223442244333234631.",
				".1541164424443444234422361..",
				"15451734444324334344442361..",
				".12244432443345544444334631.",
				"1555555432336661543211134361",
				"11455555552346661521...11361",
				"..11145555553366111......11.",
				".....11123333111............",
				"........1661................",
				".........11................."
			}
		}
	};

	// Keep one tiny premultiplied sheet instead of issuing per-pixel GDI calls each frame.
	struct Sheet
	{
		static constexpr int Width = 32 * static_cast<int>(std::size(Art));
		HDC dc = ::CreateCompatibleDC(nullptr);
		HBITMAP bitmap = nullptr;

		Sheet()
		{
			if (!dc) return;
			BITMAPINFO format{};
			format.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			format.bmiHeader.biWidth = Width;
			format.bmiHeader.biHeight = -32;
			format.bmiHeader.biPlanes = 1;
			format.bmiHeader.biBitCount = 32;
			void* bits = nullptr;
			bitmap = ::CreateDIBSection(dc, &format, DIB_RGB_COLORS, &bits, nullptr, 0);
			if (!bitmap) return;
			::SelectObject(dc, bitmap);
			auto* pixels = static_cast<uint32*>(bits);
			std::fill_n(pixels, Width * 32, 0u);
			int left = 2;
			for (const auto& icon : Art)
			{
				int height = 0;
				while (height < 28 && icon.rows[height][0]) ++height;
				const int top = (32 - height) / 2 - (icon.type == Protocol::ITEM_TYPE_ROD ? 0 : 2);
				for (int y = 0; y < height; ++y)
					for (int x = 0; x < 28; ++x)
					{
						const char c = icon.rows[y][x];
						if (c >= '1' && c <= '7')
							pixels[(top + y) * Width + left + x] = icon.tones[c - '1'];
					}
				left += 32;
			}
		}

		~Sheet()
		{
			if (dc) ::DeleteDC(dc);
			if (bitmap) ::DeleteObject(bitmap);
		}
	};

	inline bool Draw(HDC dc, Protocol::ITEM_TYPE type, int x, int y, int scale)
	{
		for (int i = 0; i < static_cast<int>(std::size(Art)); ++i)
		{
			if (Art[i].type != type) continue;
			static const Sheet sheet;
			if (!sheet.bitmap) return false;
			const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(dc, x, y, 32 * scale, 32 * scale, sheet.dc, 32 * i, 0, 32, 32, blend);
			return true;
		}
		return false;
	}
}
