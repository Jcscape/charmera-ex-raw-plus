"""Firmware addresses for each supported Charmera build (RAM addresses; file offset = RAM + 0x200).

This table is the single source of truth: build.py, build_payload.py (which turns it into a C
header for the mods) and the emulators all read it.

Builds (all carry the version stamp 202505201029, so the stamp cannot tell them apart):
  v008  JH5408 v006/v008_test, SuperPix SP140A-class sensor; the build the mods were written and
        tested on.
  v012  JH5408 v012 (compiled 2026-01-12), OmniVision OV9732 sensor. Ported by mapping every
        v008 address with masked-instruction matching and checking each patched function for
        equivalence (see docs/PORTING_V012.md). Installed and working on one camera (2026-12-03).
"""
import hashlib
import struct

HDR = 0x200
FIRMWARE_END = 0x169000          # firmware + resources, both builds (resource pack is identical)

BUILDS = {
    "v008": {
        "sha1": "91499bd3bff3acde053cb8c8255a73cdeb6e3d33",   # file 0x000000-0x168FFF
        # word that differs between builds: the sprintf veneer's Thumb target
        "id": (0xDE760, 0x000DA8E5),
        # chroma gain the stock "normal" mode sends with the second color command;
        # film looks are written for 32 = normal
        "gain_normal": 32,
        "addr": {
            # firmware functions
            "OPEN": 0xE2E48, "READ": 0xE2EA8, "WRITE": 0xE3130, "CLOSE": 0xE28E0, "LSEEK": 0xE2D80,
            "FSTAT": 0xE2A54, "FINDFIRST": 0xE297C, "CHDIR": 0xE27CC, "MKDIR": 0xE2DEC,
            "SPRINTF": 0xDE758, "DELAY": 0x90170, "TICKS": 0x90344, "MALLOC": 0x544, "FREE": 0x560,
            "RECEIVE": 0x25A44, "CDSP_COLOR_A": 0x645E4, "CDSP_COLOR_B": 0x64644,
            "SET_WB": 0x6493C, "EDGE_SEND": 0x648E4, "EDGE_HW": 0x9A050, "EDGE_UPDATE": 0x66698,
            "GAMMA_LOAD": 0x98758, "SET_EV": 0x64768, "STOCK_OVERLAY": 0xED08,
            "EV_GETTER": 0x1F4CC, "WB_GETTER": 0x1FB9C, "FILTER_ICON": 0x21BAC,
            # RAM data
            "MODE_BYTE": 0x10FC85, "SETTINGS": 0x11089C, "RAW_SLOT": 0x107260, "RAW_RECORD": 0x149338, "EDGE_CTX_PTR": 0x1492DC,
            "PHOTO_PATH": 0x10B568, "CARD_STATE": 0x110DC4, "SOUND_TABLE": 0x110344,
            "DIRENT": 0x110C54, "EDGE_CONFIG": 0xF5ACC,
            # patch sites
            "SETTER": 0x2D374, "EV_READ_CALL": 0x1D084, "WB_READ_CALL": 0x1D08C,
            "EDGE_INIT_CALL": 0x64A58, "CAPTURE_OVERLAY_CALL": 0x6E0E4,
            "FLASH_READ_1": 0x1DF58, "FLASH_READ_2": 0x1DEFC, "GAMMA_LOAD_CALL": 0x66B8C,
            "MODE_CLAMP_DOWN": 0x1DCA0, "MODE_CLAMP_UP": 0x1DD34, "CAPTURE_FRAME_GATE": 0xED1C,
            "CAPTURE_TWOTONE_GATE_1": 0x6DC1C, "CAPTURE_TWOTONE_GATE_2": 0x6E0B0,
            "PREVIEW_TWOTONE_GATE": 0x160F0, "PREVIEW_FRAME_LDRB": 0x1605C,
            "PREVIEW_FRAME_GATE": 0x16060, "FILTER_ICON_CALL": 0x1DCC4, "RECEIVE_CALL": 0x1D614,
            "PHOTO_FINISH": 0x1D294, "PHOTO_FINISH_CALL": 0x1D824,
            "PREVIEW_DRAW": 0x1580C, "PREVIEW_DRAW_CALL": 0x161A8,
            "RECEIVE_POLL": 0x25AE0, "PHOTO_BUSY": 0x11033A,
            "PHOTO_FILM_ENTRY_CALL": 0x1D5B4, "FILM_DOWN_CALL": 0x1DCA4, "FILM_UP_CALL": 0x1DD40,
            "PHOTO_SHUTTER": 0x1D0A4, "PHOTO_SHUTTER_CALL": 0x1DF3C,
            "SOUND_CLICK_STORE": 0x1E250, "SOUND_POWEROFF_STORE": 0x1E268,
            "SOUND_SHUTTER_STORE": 0x1E280, "NEXT_STATE_LITERAL": 0x6514,
            "LOADER": 0x21624, "LOADER_END": 0x216D0, "LOADER_RESULT": 0x216AC,
            # photo mode's filter-mode limits: "moveq r0, #0xb" (wrap down) and "cmp r0, #0xb" (up)
            "MODE_WRAP_DOWN": 0x1DC80, "MODE_LIMIT_UP": 0x1DD14,
            # pointer to the date-stamp font, set at run time (logged only)
            "STAMP_FONT_PTR": 0x110E2C,
            # UI theme: the resource image decoder (GPZP -> RGB565), its UI call sites, and the two
            # literal words holding the yellow menu-background fill (0xF609F609)
            "IMG_DECODE": 0xFB8, "IMG_CALL_BLIT": 0x18648, "IMG_CALL_DET": 0x1AF1C,
            "IMG_CALL_HOME": 0x24FA0, "IMG_CALL_PLAY": 0x75680,
            "UI_FILL_1": 0x178A0, "UI_FILL_2": 0x19030,
            # the word-fill routine and its two calls that fill those backgrounds (160x80)
            "WORD_FILL": 0x4AC, "UI_FILL_CALL_1": 0x17068, "UI_FILL_CALL_2": 0x18B2C,
            "UI_FILL_CALL_3": 0x17C60, "UI_FILL_CALL_4": 0x17E6C, "UI_FILL_CALL_5": 0x17EC8,
            "UI_FILL_CALL_6": 0x18030, "UI_FILL_CALL_7": 0x19F80,
            # Settings page: its handler (entry hooked), the string lookup (lang, id) and its two
            # calls, and the page's item list (string ids; FORMAT 0x38 is item 6)
            "SETTINGS_HANDLER": 0x19270, "STR_LOOKUP": 0x23760, "STR_CALL_1": 0x23914,
            "STR_CALL_2": 0x24BD4, "SETTINGS_ITEMS": 0xFFCBA,
            # literal holding the UI draw state's address; state+0x18 -> {buffer, offset}, the
            # 160x80 screen being drawn (see 0x17000)
            "UI_STATE_LIT": 0x16FF4,
            # resource pack access as the stock frame loader (0xeab4) uses it: open by name,
            # size, read (photo frames F_*.GPZP and preview overlays PV0*.GPZP)
            "RES_OPEN": 0x1310, "RES_SIZE": 0x173C, "RES_READ": 0x1520,
            # stock updater and what it calls (emulate_updater.py)
            "UPGRADE": 0x2117C, "UPD_FINISHED": 0x30F08, "FLASH_ERASE64K": 0x1B20,
            "FLASH_PROGRAM": 0x1AEC, "FLASH_READ": 0x119C,
            "UPD_NOP_1": 0x208F0, "UPD_NOP_2": 0x2FF88, "UPD_NOP_3": 0x8FC80, "UPD_NOP_4": 0x30B60,
            "UPD_NOP_5": 0x30CF4, "UPD_NOP_6": 0x284B4, "LED": 0x30E00,
        },
        # expected words at the BL patch sites (they encode PC-relative offsets)
        "words": {
            "EV_READ_CALL": 0xEB000910, "WB_READ_CALL": 0xEB000AC2, "EDGE_INIT_CALL": 0xEBFFFFA1,
            "CAPTURE_OVERLAY_CALL": 0xEBFE8307, "GAMMA_LOAD_CALL": 0xEB00C6F1,
            "FILTER_ICON_CALL": 0xEB000FB8, "RECEIVE_CALL": 0xEB00210A,
            "PHOTO_FINISH_CALL": 0xEBFFFE9A, "PREVIEW_DRAW_CALL": 0xEBFFFD97,
            "RECEIVE_POLL": 0xE92D41FC,
            "PHOTO_FILM_ENTRY_CALL": 0xEBFFC576, "FILM_DOWN_CALL": 0xEB003DB2, "FILM_UP_CALL": 0xEB003D8B,
            "PHOTO_SHUTTER_CALL": 0xEBFFFC58,
            "IMG_CALL_BLIT": 0xEBFFA25A, "IMG_CALL_DET": 0xEBFF9825, "IMG_CALL_HOME": 0xEBFF7004,
            "IMG_CALL_PLAY": 0xEBFE2E4C,
            "UI_FILL_CALL_1": 0xEBFFA50F, "UI_FILL_CALL_2": 0xEBFF9E5E,
            "UI_FILL_CALL_3": 0xEBFFA211, "UI_FILL_CALL_4": 0xEBFFA18E, "UI_FILL_CALL_5": 0xEBFFA177,
            "UI_FILL_CALL_6": 0xEBFFA11D, "UI_FILL_CALL_7": 0xEBFF9949,
            "STR_CALL_1": 0xEBFFFF91, "STR_CALL_2": 0xEBFFFAE1,
        },
    },
}

# v012: code below 0x39f90 is at the same address; later code moves (+0x37c ... +0x428);
# RAM variables move by -0x300; rodata near 0xf5000 by +8.
_V012_MOVED = {
    "PHOTO_BUSY": 0x11003A,
    "OPEN": 0xE3270, "READ": 0xE32D0, "WRITE": 0xE3558, "CLOSE": 0xE2D08, "LSEEK": 0xE31A8,
    "FSTAT": 0xE2E7C, "FINDFIRST": 0xE2DA4, "CHDIR": 0xE2BF4, "MKDIR": 0xE3214,
    "SPRINTF": 0xDEB80, "DELAY": 0x90598, "TICKS": 0x9076C,
    "CDSP_COLOR_A": 0x64964, "CDSP_COLOR_B": 0x649C4, "SET_WB": 0x64CBC, "EDGE_SEND": 0x64C64,
    "EDGE_HW": 0x9A478, "EDGE_UPDATE": 0x66A18, "GAMMA_LOAD": 0x98B80, "SET_EV": 0x64AE8,
    "MODE_BYTE": 0x10F985, "SETTINGS": 0x11059C, "EDGE_CTX_PTR": 0x148FDC,
    "PHOTO_PATH": 0x10B268, "CARD_STATE": 0x110AC4, "SOUND_TABLE": 0x110044,
    "DIRENT": 0x110954, "EDGE_CONFIG": 0xF5AD4, "STAMP_FONT_PTR": 0x110B2C,
    "IMG_CALL_PLAY": 0x759FC, "SETTINGS_ITEMS": 0xFFCE2,
    "EDGE_INIT_CALL": 0x64DD8, "CAPTURE_OVERLAY_CALL": 0x6E460, "GAMMA_LOAD_CALL": 0x66F0C,
    "CAPTURE_TWOTONE_GATE_1": 0x6DFA0, "CAPTURE_TWOTONE_GATE_2": 0x6E42C,
    "UPD_NOP_3": 0x900A8,
}
BUILDS["v012"] = {
    "sha1": "2cc13517f5b88d3253f5cde7b5fcde9e43df5fce",
    "id": (0xDEB88, 0x000DAD0D),
    "gain_normal": 48,
    "addr": {**BUILDS["v008"]["addr"], **_V012_MOVED},
    "words": {**BUILDS["v008"]["words"],
              "CAPTURE_OVERLAY_CALL": 0xEBFE8228, "GAMMA_LOAD_CALL": 0xEB00C71B,
              "IMG_CALL_PLAY": 0xEBFE2D6D},
}


def identify(image, offset=HDR):
    """Return the build name of a flash image (offset=0x200) or RAM image (offset=0), or None.

    Uses the id word, so it also works on images the loader has been added to."""
    for name, b in BUILDS.items():
        at, word = b["id"]
        if len(image) >= at + offset + 4 and struct.unpack_from("<I", image, at + offset)[0] == word:
            return name
    return None


def identify_factory(image):
    """Return the build whose factory firmware region (0x000000-0x168FFF) this is, or None."""
    h = hashlib.sha1(image[:FIRMWARE_END]).hexdigest()
    return next((n for n, b in BUILDS.items() if b["sha1"] == h), None)


def c_header(name):
    """C header text with FW_<NAME> defines for one build."""
    b = BUILDS[name]
    lines = [f"/* Generated by build_payload.py from tools/fwaddrs.py for build {name}. */",
             "#ifndef FW_ADDRS_H", "#define FW_ADDRS_H",
             f'#define FW_BUILD_NAME "{name}"',
             f"#define FW_ID_ADDR 0x{b['id'][0]:X}u", f"#define FW_ID_WORD 0x{b['id'][1]:08X}u",
             f"#define FW_GAIN_NORMAL {b['gain_normal']}"]
    lines += [f"#define FW_{k} 0x{v:X}u" for k, v in sorted(b["addr"].items())]
    lines += [f"#define FW_WORD_{k} 0x{v:08X}u" for k, v in sorted(b["words"].items())]
    lines.append("#endif")
    return "\n".join(lines) + "\n"
