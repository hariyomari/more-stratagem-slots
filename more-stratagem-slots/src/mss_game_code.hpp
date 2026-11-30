#pragma once

#include "mss.hpp"
#include "mss_game.hpp"

namespace game
{

struct CodeCheck
{
    uint32_t rva;
    const char* pattern;
    const char* name;
};

// The code every slot count needs.
inline const CodeCheck kCode[] = {
    {
        .rva = rva::kNodeSetPosition,
        .pattern = "48 89 5C 24 18 48 89 6C 24 20 48 89 54 24 10 56 57 41 57 48 83 EC 20 F3",
        .name = "node position",
    },
    {
        .rva = rva::kNodeSetPivot,
        .pattern = "48 83 EC 28 F3 0F 10 41 2C 4C 8B C9 48 89 54 24 30 0F 2E 44 24 30 7A 10",
        .name = "node pivot",
    },
    {
        .rva = rva::kNodeSetAnchor,
        .pattern = "48 83 EC 28 F3 0F 10 41 3C 4C 8B C9 48 89 54 24 30 0F 2E 44 24 30 7A 10",
        .name = "node anchor",
    },
    {
        .rva = rva::kNodeAddChild,
        .pattern = "40 53 48 83 EC 20 4C 8B CA 48 8B D9 48 8B 91 E0 00 00 00 48 85 D2 74 54",
        .name = "node add child",
    },
    {
        .rva = rva::kPlaySound,
        .pattern = "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 8B DA",
        .name = "play sound",
    },
    {
        .rva = rva::kAugment,
        .pattern = "48 89 5C 24 18 55 56 41 56 48 81 EC 60 06 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4",
        .name = "loadout additions",
    },
    {
        .rva = rva::kHistory,
        .pattern =
            "48 8B C4 48 89 58 08 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 D8 F5 FF FF 48 81 EC 80 0B 00 00",
        .name = "player history",
    },
    {
        .rva = rva::kLoadAssets,
        .pattern =
            "40 55 56 41 57 48 83 EC 30 48 8B F1 4C 89 4C 24 28 45 84 C0 4C 89 74 24 60 48 8D 0D",
        .name = "player history load",
    },
    {
        .rva = rva::kActivate,
        .pattern =
            "40 55 53 41 54 41 55 41 56 48 8D 6C 24 D1 48 81 EC D0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 "
            "89 45 FF 4C 8B 15 56 E7 E0 02",
        .name = "stratagem activation",
    },
    {
        .rva = rva::kReset,
        .pattern = "48 89 5C 24 20 48 89 4C 24 08 55 56 57 41 54 41 55 48 83 EC 20 3B 15",
        .name = "player history reset",
    },
    {
        .rva = rva::kListOpen,
        .pattern = "48 8B C4 56 57 48 83 EC 68 0F B6 F2 48 8B F9 38 91 10 77 03 00 0F 84",
        .name = "stratagem list open",
    },
    {
        .rva = rva::kLocalPeerRead,
        .pattern = "48 8B 05 B8 FC BD 01 48 8D 95 F0 02 00 00 48 8B 88 98 B3 00 00",
        .name = "local player id",
    },
    {
        .rva = rva::kCopyLoadout,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 66 0F 6F 05 "
            "?? ?? ?? ?? 48 8D 8A 50 01 00 00 48 8B 35 E0 AE 11 02",
        .name = "player history copy",
    },
    {
        .rva = rva::kCooldownTable,
        .pattern = "4C 8D 2D ?? ?? ?? ?? 48 C1 E7 04",
        .name = "stratagem cooldown's info table",
    },
};
constexpr auto kCodeCount = sizeof kCode / sizeof kCode[0];

// The loadout screen's code. Checked at the start whatever the count, hooked once the count first
// goes above 4.
inline const CodeCheck kLoadoutCode[] = {
    {
        .rva = rva::kRefresh,
        .pattern =
            "40 55 56 41 54 41 55 48 8D AC 24 78 F0 FF FF B8 88 10 00 00 E8 ?? ?? ?? ?? 48 2B E0",
        .name = "refresh",
    },
    {
        .rva = rva::kBuildPanel,
        .pattern =
            "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0",
        .name = "build panel",
    },
    {
        .rva = rva::kCommit,
        .pattern =
            "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 50 0A 00 00 48 8B 05 ?? ?? ?? ?? 48 33",
        .name = "commit",
    },
    {
        .rva = rva::kWidgetInit,
        .pattern = "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 41 56 41 57 48 8B EC 48",
        .name = "slot widget init",
    },
    {
        .rva = rva::kWidgetSetType,
        .pattern = "48 89 5C 24 08 57 48 83 EC 20 8B FA 48 8D 99 80 03 00 00 89 B9 8C 12 00",
        .name = "slot widget set type",
    },
    {
        .rva = rva::kNodeSetSize,
        .pattern = "48 89 5C 24 18 48 89 6C 24 20 48 89 54 24 10 56 57 41 57 48 83 EC 20 F3",
        .name = "node size",
    },
    {
        .rva = rva::kSpecialMode,
        .pattern = "40 53 48 81 EC 50 08 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4",
        .name = "special mode",
    },
    {
        .rva = rva::kHover,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 41 0F B6 E8 48 8D 99 F8",
        .name = "hover",
    },
    {
        .rva = rva::kNav,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B EA 48 8B F9 45 84",
        .name = "navigation",
    },
    {
        .rva = rva::kSetFocus,
        .pattern = "48 89 5C 24 08 57 48 83 EC 20 8B 81 6C D9 00 00 48 8B F9 8B DA 3B C2 0F 84",
        .name = "set focus",
    },
    {
        .rva = rva::kSetSlot,
        .pattern =
            "83 FA 04 0F 83 BC 00 00 00 48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 41 8B D8 8B",
        .name = "set slot",
    },
    {
        .rva = rva::kOpenPicker,
        .pattern =
            "40 57 48 81 EC A0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 80 B9 08 28",
        .name = "open picker",
    },
    {
        .rva = rva::kClosePicker,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 0F B6",
        .name = "close picker",
    },
    {
        .rva = rva::kPickerInput,
        .pattern =
            "48 89 5C 24 10 48 89 6C 24 18 56 57 41 55 41 56 41 57 48 83 EC 50 48 8B F9 48 8B EA",
        .name = "picker input",
    },
    {
        .rva = rva::kStableToType,
        .pattern = "85 C9 74 65 BA 01 00 00 00 4C 8D 0D ?? ?? ?? ?? 44 8B C2 4D 8B D1",
        .name = "stable id to type",
    },
    {
        .rva = rva::kInputIndex,
        .pattern = "83 F9 0C 77 1D 4C 8D 05 ?? ?? ?? ?? 8B C1 41 8B 94 80",
        .name = "input index",
    },
    {
        .rva = rva::kNavDir,
        .pattern = "40 53 48 83 EC 20 48 8B D9 48 B9 00 00 00 00 04 00 00 00 E8",
        .name = "navigation direction",
    },
    {
        .rva = rva::kCursorOver,
        .pattern = "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 0D ?? ?? ?? ?? 48 8B",
        .name = "cursor over",
    },
    {
        .rva = rva::kApplyState,
        .pattern = "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 50 48 8B 05 ?? ?? ?? ?? 48 33",
        .name = "slot widget state",
    },
    {
        .rva = rva::kIsHovered,
        .pattern = "40 53 48 83 EC 20 48 8B D9 0F B7 89 88 12 00 00 0F B6 C1 C0 E8 02 A8 01",
        .name = "slot widget hovered",
    },
    {
        .rva = rva::kBroadcastCommit,
        .pattern = "48 8D 8B 78 5B 00 00 E8 47 94 FF FF 48 8B 93 F0 ED 01 00",
        .name = "lobby broadcast's commit",
    },
    {
        .rva = rva::kScreenCards,
        .pattern = "48 8D B7 ?? ?? ?? ??",
        .name = "loadout screen's cards",
    },
};
constexpr auto kLoadoutCodeCount = sizeof kLoadoutCode / sizeof kLoadoutCode[0];

// Without it a card's record isn't cut to a lower count until the player picks a stratagem.
inline const char kCommitBroadcastCode[] =
    "40 55 53 57 41 56 48 8D AC 24 08 F3 FF FF 48 81 EC F8 0D 00 00 48 8B 05 "
    "?? ?? ?? ?? 48 33 C4";

// Without the label's code the pages still work, with no label.
inline const CodeCheck kLabelCode[] = {
    {
        .rva = rva::kListUpdate,
        .pattern = "40 53 55 56 57 41 56 48 81 EC C0 00 00 00 44 3B 05 ?? ?? ?? ?? 41 8B D8",
        .name = "stratagem list update",
    },
    {
        .rva = rva::kTextInit,
        .pattern =
            "48 89 5C 24 08 57 48 83 EC 20 BA 09 00 00 00 48 8B D9 E8 ?? ?? ?? ?? 33 FF C7 83 18 01 00 00 "
            "FF FF FF FF",
        .name = "text node init",
    },
    {
        .rva = rva::kTextFont,
        .pattern = "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 30 8B F2 4C 8D 35",
        .name = "text font",
    },
    {
        .rva = rva::kNodeLayout,
        .pattern = "40 53 48 83 EC 70 48 8B D9 8B 09 8B C1 C1 E8 12 83 E0 0F 83 F8 0B",
        .name = "node layout",
    },
    {
        .rva = rva::kTextChanged,
        .pattern = "48 83 EC 28 8B 91 B8 00 00 00 4C 8B C9 8B C2 83 C8 02 89 81 B8 00 00 00",
        .name = "text changed",
    },
    {
        .rva = rva::kTextRelease,
        .pattern = "4C 8B 0D ?? ?? ?? ?? 41 8B 89 10 80 03 00 85 C9 0F 84",
        .name = "text cache release",
    },
    {
        .rva = rva::kNodeSetLayer,
        .pattern = "48 83 EC 28 4C 8B C9 66 39 91 BC 00 00 00 75 07 32 C0",
        .name = "node layer",
    },
    {
        .rva = rva::kNodeSetAlpha,
        .pattern = "40 57 48 83 EC 20 F3 0F 10 41 44 48 8B F9 0F 2E C1",
        .name = "node alpha",
    },
    {
        .rva = rva::kNodeSetColor,
        .pattern =
            "48 89 5C 24 10 48 89 6C 24 18 56 57 41 57 48 83 EC 20 F3 0F 10 41 48 48 8B F2 0F 2E 02",
        .name = "node colour",
    },
    {
        .rva = rva::kNodeSetVisible,
        .pattern = "48 83 EC 28 44 8B 01 4C 8B D1 41 8B C0 45 8B C8 83 E0 EF 41 83 C9 10 84 D2",
        .name = "node visible",
    },
};
constexpr auto kLabelCodeCount = sizeof kLabelCode / sizeof kLabelCode[0];

// The fold strip needs this and the label's code, for its text node. Without them every row always
// shows.
inline const char kNodeInitCode[] =
    "48 89 5C 24 10 57 48 83 EC 20 0F 28 05 ?? ?? ?? ?? 33 FF 4C 8B 05 ?? ?? ?? ?? 48 "
    "8B D9 0F 11 41";
// Without these the strip has no outline.
inline const char kFrameInitCode[] =
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 "
    "44 24 28 0F 28 05 ?? ?? ?? ?? 8B F2 0F 28 C8 C7 81 80 09 00 00";
inline const char kFrameLayoutCode[] =
    "48 89 5C 24 18 55 56 57 48 83 EC 20 F3 0F 10 91 80 09 00 00 48 8B E9 48 8B 41 "
    "0C 0F 28 CA F3 0F 58 CA 48 89 44 24 48";

// Without the Eagles' code the pages still work, but Eagle Rearm reaches only the page shown.
inline const CodeCheck kEagleCode[] = {
    {
        .rva = rva::kCooldown,
        .pattern =
            "40 53 41 54 41 57 48 83 EC 40 48 8B D9 45 8B E0 33 C9 4C 8B FA 44 8B 93 00 D2 02 00",
        .name = "stratagem cooldown",
    },
    {
        .rva = rva::kCooldownTime,
        .pattern = "48 8B 05 F0 9F FC 01 48 8B 48 18 48 89 8C 1F D0 01 00 00",
        .name = "stratagem cooldown's clock",
    },
    {
        .rva = rva::kCooldownSystems,
        .pattern = "48 8B C4 44 88 40 18 89 50 10 56 41 54 41 55 48 81 EC C0 00 00 00 48 8B 35",
        .name = "stratagem cooldown (systems)",
    },
    {
        .rva = rva::kEaglesSpent,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 3B 15",
        .name = "Eagle uses spent",
    },
    {
        .rva = rva::kEaglesUsed,
        .pattern =
            "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 20 33 DB 48 8B F2 39 9A 88 07 00 00",
        .name = "Eagle uses below full",
    },
    {
        .rva = rva::kArmedQuery,
        .pattern = "48 8B 05 31 71 C8 02 45 33 C9 44 8B 50 1C 45 85 D2 74 2F 4C 8B 58 60",
        .name = "stratagem in hand by row",
    },
};
constexpr auto kEagleCodeCount = sizeof kEagleCode / sizeof kEagleCode[0];

// Parking needs this and the label's and the Eagles' code. Without any of them nothing is parked.
inline const CodeCheck kParkCode[] = {
    {
        .rva = rva::kAvailable,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 70 48 8B 05 "
            "?? ?? ?? ?? 48 33 C4 48 89 44 24 60 41 8B C0 45 33",
        .name = "stratagem available",
    },
    {
        .rva = rva::kStratagemsRead,
        .pattern = "48 8B 35 D8 8D CB 02 45 33 F6 3B 15",
        .name = "stratagem input's system",
    },
};
constexpr auto kParkCodeCount = sizeof kParkCode / sizeof kParkCode[0];

// The in-hand record's layout, as the game's setter writes it. Without it, or without the Eagles'
// code that finds the records, the pages can't follow a stratagem in hand and are locked while one
// is being activated.
inline const CodeCheck kHandCode[] = {
    {
        .rva = rva::kHandSet,
        .pattern =
            "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 20 48 8B 3D",
        .name = "stratagem in hand",
    },
    {
        .rva = rva::kHandSetTwin,
        .pattern = "49 6B F6 4C 48 03 77 50 E8",
        .name = "stratagem in hand's twin record",
    },
    {
        .rva = rva::kHandSetRow,
        .pattern = "48 8B 4F 60 BA ?? ?? ?? ?? 41 8B 44 24 04 89 44 0B 18",
        .name = "stratagem in hand's row",
    },
    {
        .rva = rva::kHandSetType,
        .pattern = "48 8B 4F 60 BA ?? ?? ?? ?? 41 8B 04 24 89 44 0B 08",
        .name = "stratagem in hand's type",
    },
    {
        .rva = rva::kHandSetFields,
        .pattern =
            "F2 41 0F 10 04 24 48 8B 5C 24 40 48 8B 6C 24 48 48 8B 7C 24 58 F2 0F 11 06 41 8B 44 24 08 "
            "89 46 08",
        .name = "stratagem in hand's twin fields",
    },
};
constexpr auto kHandCodeCount = sizeof kHandCode / sizeof kHandCode[0];

// Without it a thrown stratagem that ends without being activated, after a page change, marks the
// wrong row for 2 s.
inline const char kBallEndedCode[] =
    "41 56 48 83 EC 50 3B 15 ?? ?? ?? ?? 4D 8B F0 4C 8B 15 ?? ?? ?? ?? 0F 84 8C 01 00 "
    "00 45 8B 4A 60 45 8B 5A 68";

} // namespace game
