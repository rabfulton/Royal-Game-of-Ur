.pragma library

// Indexed by MatchController.EnvironmentSetting. Positions and distances are in mm.
const settings = [
    { // Courtyard
        panorama: "courtyard", probeExposure: 0.86,
        keyRotation: Qt.vector3d(-23, -142, 0), keyColor: "#ffdaaa", keyPower: 1.58,
        ambient: "#382e26", shadow: 74,
        fillColor: "#f2dfc6", fillPower: 0.38, rimColor: "#ffbe73", rimPower: 0.26,
        tableTint: "#c4b8ac", tableRelief: 0.70,
        exposure: 1.04, whitePoint: 1.0, saturation: 0.98
    },
    { // River Terrace
        panorama: "river_terrace", probeExposure: 0.90,
        keyRotation: Qt.vector3d(-25, 140, 0), keyColor: "#ffe5bf", keyPower: 1.62,
        ambient: "#293441", shadow: 72,
        fillColor: "#c4e2ff", fillPower: 0.44, rimColor: "#ffd4a8", rimPower: 0.28,
        tableTint: "#b0acaa", tableRelief: 0.70,
        exposure: 1.02, whitePoint: 1.0, saturation: 0.94
    },
    { // Dusk Workshop
        panorama: "dusk", probeExposure: 0.68,
        keyRotation: Qt.vector3d(-17, -148, 0), keyColor: "#ffa359", keyPower: 1.72,
        ambient: "#222836", shadow: 76,
        fillColor: "#8ab6c9", fillPower: 0.38, rimColor: "#ffbe73", rimPower: 0.28,
        tableTint: "#bdaba2", tableRelief: 0.68,
        exposure: 1.06, whitePoint: 1.0, saturation: 0.95
    },
    { // Lamplit Room
        panorama: "lamplit", probeExposure: 0.56,
        keyRotation: Qt.vector3d(-28, -135, 0), keyColor: "#ffb978", keyPower: 0.88,
        ambient: "#241f26", shadow: 78,
        fillColor: "#b0b8c9", fillPower: 0.29, rimColor: "#ffcf9c", rimPower: 0.24,
        lampColor: "#ffac61", lampPower: 3.4, lampFalloff: 0.70,
        tableTint: "#997e71", tableRelief: 0.56,
        exposure: 1.0, whitePoint: 1.0, saturation: 0.92
    },
    { // Museum
        panorama: "", probeExposure: 1.0,
        keyRotation: Qt.vector3d(-44, -140, 0), keyColor: "#fff7ee", keyPower: 1.32,
        ambient: "#454548", shadow: 62,
        fillColor: "#e0e7f2", fillPower: 0.52, rimColor: "#fff4de", rimPower: 0.40,
        tableTint: "#857d7d", tableRelief: 0.30,
        exposure: 1.04, whitePoint: 1.0, saturation: 0.93
    }
]
