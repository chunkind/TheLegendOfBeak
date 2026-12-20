#pragma once

#include "../Common/VillageMap.h"
#include <windows.h>

namespace MapSettingsDialog
{
	bool Show(HWND owner, VillageMap::Id id);
}
