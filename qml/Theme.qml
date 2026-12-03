pragma Singleton

import QtQuick

QtObject {
    id: root

    property bool dark: true
    property int radius: 14

    readonly property color bg: dark ? "#000000" : "#eef2f7"
    readonly property color sidebar: dark ? "#070707" : "#ffffff"
    readonly property color card: dark ? "#101010" : "#ffffff"
    readonly property color cardAlt: dark ? "#161616" : "#f7f9fc"
    readonly property color text: dark ? "#ededed" : "#243447"
    readonly property color muted: dark ? "#9a9a9a" : "#66788a"
    readonly property color border: dark ? "#2b2b2b" : "#c9d6e6"
    readonly property color borderSoft: dark ? "#202020" : "#e6ecf4"
    readonly property color track: dark ? "#1b1b1b" : "#edf2f8"
    readonly property color chip: dark ? "#1f1f1f" : "#eef3fa"
    readonly property color grid: dark ? "#262626" : "#e6edf5"
    readonly property color highlight: dark ? "#35506e" : "#ffe08a"

    readonly property color accent: dark ? "#8fb3e0" : "#4a6fa5"
    readonly property color accentStrong: dark ? "#6f95c4" : "#3a5a8a"
    readonly property color button: dark ? "#5f86bb" : "#4a6fa5"
    readonly property color buttonHover: dark ? "#6f95c4" : "#3a5a8a"
    readonly property color buttonText: dark ? "#f5f9ff" : "#ffffff"
    readonly property color contrastText: "#ffffff"

    readonly property color success: dark ? "#4cc38a" : "#2e7d5b"
    readonly property color successBg: dark ? "#10261b" : "#e8f5ef"
    readonly property color successText: dark ? "#8fdcb5" : "#1e6b4d"

    readonly property color warning: dark ? "#e0a640" : "#b7791f"
    readonly property color warningBg: dark ? "#2b220c" : "#fff8e1"
    readonly property color warningText: dark ? "#f0c674" : "#7a5b00"

    readonly property color danger: dark ? "#ef7b73" : "#b3261e"
    readonly property color dangerBg: dark ? "#2a1111" : "#fdecea"
    readonly property color dangerText: dark ? "#f2a6a0" : "#b3261e"
}
