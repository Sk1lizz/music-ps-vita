#include "ime.h"

#ifdef __VITA__

#include <SDL2/SDL.h>

#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

// UTF-8 -> UTF-16LE (BMP only, astral chars become '?')
void utf8To16(const std::string& s, SceWChar16* out, size_t outLen) {
    size_t j = 0;
    size_t i = 0;
    while (i < s.size() && j + 1 < outLen) {
        unsigned char c = s[i];
        unsigned cp;
        if (c < 0x80) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = '?'; // astral — replace
            i += 4;
        } else {
            cp = '?';
            i += 1;
        }
        out[j++] = (SceWChar16)cp;
    }
    out[j] = 0;
}

// UTF-16LE -> UTF-8
std::string utf16To8(const SceWChar16* s) {
    std::string out;
    while (*s) {
        unsigned cp = *s++;
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

} // namespace

bool vitaShowTextInput(const std::string& title, const std::string& initial,
                       std::string& out) {
    static const int MAX = 64;
    static SceWChar16 titleBuf[MAX + 1];
    static SceWChar16 initialBuf[MAX + 1];
    static SceWChar16 inputBuf[MAX + 1];

    utf8To16(title, titleBuf, MAX + 1);
    utf8To16(initial, initialBuf, MAX + 1);
    std::memset(inputBuf, 0, sizeof inputBuf);

    SceImeDialogParam param;
    sceImeDialogParamInit(&param);
    param.supportedLanguages = 0x0001FFFF; // all languages incl. Russian
    param.languagesForced = SCE_TRUE;
    param.type = SCE_IME_TYPE_DEFAULT;
    param.maxTextLength = MAX;
    param.title = titleBuf;
    param.initialText = initialBuf;
    param.inputTextBuffer = inputBuf;

    int rc = sceImeDialogInit(&param);
    if (rc < 0) return false;

    bool ok = false;
    while (true) {
        int status = sceImeDialogGetStatus();
        if (status == SCE_IME_DIALOG_BUTTON_ENTER) {
            out = utf16To8(inputBuf);
            ok = true;
            break;
        }
        if (status == SCE_IME_DIALOG_BUTTON_CLOSE) break;
        SDL_Delay(16);
    }
    sceImeDialogTerm();
    return ok;
}

#endif // __VITA__
