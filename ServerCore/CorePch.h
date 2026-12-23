#pragma once

#include <string>
#include <vector>
#include <list>
#include <queue>
#include <stack>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <random>

#ifdef __linux__
#include <arpa/inet.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <climits>
#include <cmath>
using BYTE = unsigned char;
#define OUT
#else
#include <winsock2.h>
#include <mswsock.h>
#include <ws2tcpip.h>
#include <windows.h>
#endif
#include <chrono>
#include <iostream>
using namespace std;

#include "Types.h"
#include "CoreMacro.h"
#ifdef __linux__
#include <cassert>
#include "SendBuffer.h"
#include "../Server/Linux/Session.h"

inline uint64 GetTickCount64()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
#else
#include "CoreTLS.h"
#include "CoreGlobal.h"

#include <assert.h>
#include "SocketUtils.h"
#include "SendBuffer.h"
#include "Session.h"

#pragma comment(lib, "ws2_32.lib")
#endif