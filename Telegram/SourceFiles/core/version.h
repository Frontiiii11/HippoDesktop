/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/const_string.h"

#define TDESKTOP_REQUESTED_ALPHA_VERSION (0ULL)

#ifdef TDESKTOP_ALLOW_CLOSED_ALPHA
#define TDESKTOP_ALPHA_VERSION TDESKTOP_REQUESTED_ALPHA_VERSION
#else // TDESKTOP_ALLOW_CLOSED_ALPHA
#define TDESKTOP_ALPHA_VERSION (0ULL)
#endif // TDESKTOP_ALLOW_CLOSED_ALPHA

// used in Updater.cpp and Setup.iss for Windows
constexpr auto AppId = "{D3BADBEA-14D9-46C4-A14F-DDB72CB9DA38}"_cs;
constexpr auto AppNameOld = "HippoGram for Windows"_cs;
constexpr auto AppName = "HippoGram Desktop"_cs;
constexpr auto AppFile = "HippoGram"_cs;
constexpr auto AppVersion = 7005001;
constexpr auto AppVersionStr = "7.5.1";
// Shown in the interface. AppVersion above stays the Telegram base version.
constexpr auto HippoVersionStr = "0.0.2";
constexpr auto AppBetaVersion = false;
constexpr auto AppAlphaVersion = TDESKTOP_ALPHA_VERSION;
