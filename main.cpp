#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>
#include <iostream>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

using namespace std;

const int WINDOW_W = 640;
const int WINDOW_H = 820;
const int GRID_SIZE = 8;
const int CELL_SIZE = 60;
const int GRID_X = (WINDOW_W - GRID_SIZE * CELL_SIZE) / 2;
const int GRID_Y = 125;

const int TRAY_Y = 635;
const int TRAY_SLOT_W = 190;
const int TRAY_SLOT_H = 145;
const int PREVIEW_CELL = 24;

enum ScreenMode {
    SCREEN_START,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_GAMEOVER
};

struct CellOffset {
    int dr;
    int dc;
};

struct BlockShape {
    vector<CellOffset> cells;
    int colorId;
};

struct AssetPack {
    SDL_Texture* bg = nullptr;
    SDL_Texture* startBg = nullptr;
    SDL_Texture* pauseBg = nullptr;
    SDL_Texture* gameOverBg = nullptr;

    SDL_Texture* btnStart = nullptr;
    SDL_Texture* btnPause = nullptr;
    SDL_Texture* btnSoundOn = nullptr;
    SDL_Texture* btnSoundOff = nullptr;
    SDL_Texture* btnResume = nullptr;
    SDL_Texture* btnRetry = nullptr;
    SDL_Texture* btnExit = nullptr;

    vector<SDL_Texture*> blockTextures;

    Mix_Chunk* sfxPlace = nullptr;
    Mix_Chunk* sfxClear = nullptr;
    Mix_Chunk* sfxGameOver = nullptr;
    Mix_Music* bgm = nullptr;
};

struct GameState {
    ScreenMode screen = SCREEN_START;
    int grid[GRID_SIZE][GRID_SIZE];
    BlockShape tray[3];
    bool trayUsed[3];
    int selectedIdx = -1;
    int score = 0;
    int bestScore = 0;
    int combo = 0;
    bool muted = false;

    // Điều khiển dòng chữ "duy love cún" xuất hiện ngắt quãng khi đang chơi
    Uint32 playElapsedMs = 0;
    Uint32 easterCycleMs = 0;
    bool easterVisible = false;
    Uint32 easterActiveDurationMs = 2600;
    Uint32 easterNextIntervalMs = 9500;
};

struct UIRects {
    SDL_Rect startBtn = {WINDOW_W / 2 - 125, WINDOW_H / 2 + 40, 250, 74};
    SDL_Rect soundBtn = {WINDOW_W - 116, 28, 44, 44};
    SDL_Rect pauseBtn = {WINDOW_W - 64, 28, 44, 44};

    SDL_Rect resumeBtn = {WINDOW_W / 2 - 120, WINDOW_H / 2 - 45, 240, 62};
    SDL_Rect pauseExitBtn = {WINDOW_W / 2 - 120, WINDOW_H / 2 + 35, 240, 62};

    SDL_Rect retryBtn = {WINDOW_W / 2 - 120, WINDOW_H / 2 - 10, 240, 62};
    SDL_Rect overExitBtn = {WINDOW_W / 2 - 120, WINDOW_H / 2 + 70, 240, 62};
};

bool pointInRect(int x, int y, const SDL_Rect& r) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

vector<vector<CellOffset>> getShapeTemplates() {
    return {
        {{0, 0}},
        {{0, 0}, {0, 1}},
        {{0, 0}, {1, 0}},
        {{0, 0}, {0, 1}, {0, 2}},
        {{0, 0}, {1, 0}, {2, 0}},
        {{0, 0}, {0, 1}, {0, 2}, {0, 3}},
        {{0, 0}, {1, 0}, {2, 0}, {3, 0}},
        {{0, 0}, {0, 1}, {1, 0}, {1, 1}},
        {{0, 0}, {1, 0}, {2, 0}, {2, 1}},
        {{0, 1}, {1, 1}, {2, 1}, {2, 0}},
        {{0, 0}, {0, 1}, {0, 2}, {1, 0}},
        {{0, 0}, {0, 1}, {0, 2}, {1, 2}},
        {{0, 0}, {1, 0}, {1, 1}},
        {{0, 1}, {1, 0}, {1, 1}},
        {{0, 0}, {0, 1}, {1, 1}},
        {{0, 1}, {1, 0}, {1, 1}},
        {{0, 0}, {0, 1}, {0, 2}, {1, 1}},
        {{0, 1}, {1, 0}, {1, 1}, {2, 1}},
        {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}}
    };
}

SDL_Color getPaletteColor(int colorId) {
    switch (colorId % 6) {
        case 0: return {255, 94, 126, 255};
        case 1: return {255, 177, 66, 255};
        case 2: return {46, 213, 115, 255};
        case 3: return {30, 144, 255, 255};
        case 4: return {162, 155, 254, 255};
        default: return {0, 206, 201, 255};
    }
}


SDL_Texture* loadTextureSafe(SDL_Renderer* renderer, const string& relPath) {
    string bmpPath = relPath;
    size_t dotPos = bmpPath.rfind('.');
    if (dotPos != string::npos) {
        bmpPath = bmpPath.substr(0, dotPos) + ".bmp";
    }

    vector<string> pathsToTry;
    char* basePath = SDL_GetBasePath();
    if (basePath) {
        pathsToTry.push_back(string(basePath) + bmpPath);
        pathsToTry.push_back(string(basePath) + relPath);
        SDL_free(basePath);
    }
    pathsToTry.push_back(bmpPath);
    pathsToTry.push_back(relPath);

    for (size_t i = 0; i < pathsToTry.size(); ++i) {
        const string& p = pathsToTry[i];
        SDL_Surface* surf = nullptr;
        if (p.size() >= 4 && p.substr(p.size() - 4) == ".bmp") {
            surf = SDL_LoadBMP(p.c_str());
        } else {
            surf = IMG_Load(p.c_str());
        }
        if (surf) {
            SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
            SDL_FreeSurface(surf);
            return tex;
        }
    }

    string errMsg = "Khong tai duoc: " + relPath + "\nIMG_GetError: " + string(IMG_GetError());
    cerr << "LOI TAI ANH: " << relPath
     << " | " << IMG_GetError() << endl;

return nullptr;
}


void initAssets(SDL_Renderer* renderer, AssetPack& assets) {
    assets.bg = loadTextureSafe(renderer, "assets/images/bg.png");
    assets.startBg = loadTextureSafe(renderer, "assets/images/start_bg.png");
    assets.pauseBg = loadTextureSafe(renderer, "assets/images/pause_bg.png");
    assets.gameOverBg = loadTextureSafe(renderer, "assets/images/gameover_bg.png");

    assets.btnStart = loadTextureSafe(renderer, "assets/images/btn_start.png");
    assets.btnPause = loadTextureSafe(renderer, "assets/images/btn_pause.png");
    assets.btnSoundOn = loadTextureSafe(renderer, "assets/images/btn_sound_on.png");
    assets.btnSoundOff = loadTextureSafe(renderer, "assets/images/btn_sound_off.png");
    assets.btnResume = loadTextureSafe(renderer, "assets/images/btn_resume.png");
    assets.btnRetry = loadTextureSafe(renderer, "assets/images/btn_retry.png");
    assets.btnExit = loadTextureSafe(renderer, "assets/images/btn_exit.png");

    assets.blockTextures.assign(6, nullptr);
    for (int i = 0; i < 6; ++i) {
        string p = "assets/images/block_" + to_string(i) + ".png";
        assets.blockTextures[i] = loadTextureSafe(renderer, p);
    }

    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) >= 0) {
        assets.sfxPlace = Mix_LoadWAV("assets/sounds/place.wav");
        assets.sfxClear = Mix_LoadWAV("assets/sounds/clear.wav");
        assets.sfxGameOver = Mix_LoadWAV("assets/sounds/gameover.wav");
        char* basePath = SDL_GetBasePath();

std::string bgmPath;

if (basePath != nullptr) {
    bgmPath = std::string(basePath) + "assets/sounds/bgm.mp3";
    SDL_free(basePath);
}
else {
    bgmPath = "assets/sounds/bgm.mp3";
}

assets.bgm = Mix_LoadMUS(bgmPath.c_str());

if (assets.bgm == nullptr) {
    SDL_Log("Cannot load BGM: %s", Mix_GetError());
    SDL_Log("Tried path: %s", bgmPath.c_str());
}
        if (!assets.bgm) {
    cout << "LOI NHAC: " << Mix_GetError() << endl;
}
else {
    cout << "DA TAI NHAC THANH CONG!" << endl;
}
        if (assets.bgm) {
            Mix_PlayMusic(assets.bgm, -1);
        }
    }
}

void freeAssets(AssetPack& assets) {
    SDL_Texture* singles[] = {
        assets.bg, assets.startBg, assets.pauseBg, assets.gameOverBg,
        assets.btnStart, assets.btnPause, assets.btnSoundOn, assets.btnSoundOff,
        assets.btnResume, assets.btnRetry, assets.btnExit
    };
    for (SDL_Texture* t : singles) {
        if (t) SDL_DestroyTexture(t);
    }
    for (SDL_Texture* tex : assets.blockTextures) {
        if (tex) SDL_DestroyTexture(tex);
    }
    if (assets.sfxPlace) Mix_FreeChunk(assets.sfxPlace);
    if (assets.sfxClear) Mix_FreeChunk(assets.sfxClear);
    if (assets.sfxGameOver) Mix_FreeChunk(assets.sfxGameOver);
    if (assets.bgm) Mix_FreeMusic(assets.bgm);
    Mix_CloseAudio();
}

void playSfx(const GameState& state, Mix_Chunk* chunk) {
    if (!state.muted && chunk) {
        Mix_PlayChannel(-1, chunk, 0);
    }
}

void toggleMute(GameState& state, const AssetPack& assets) {
    state.muted = !state.muted;
    if (state.muted) {
        Mix_PauseMusic();
    } else {
        if (assets.bgm) {
            if (!Mix_PlayingMusic()) {
                Mix_PlayMusic(assets.bgm, -1);
            } else {
                Mix_ResumeMusic();
            }
        }
    }
}

BlockShape randomShape(const vector<vector<CellOffset>>& templates) {
    int idx = rand() % static_cast<int>(templates.size());
    BlockShape shape;
    shape.cells = templates[idx];
    shape.colorId = rand() % 6;
    return shape;
}

void refillTray(GameState& state, const vector<vector<CellOffset>>& templates) {
    for (int i = 0; i < 3; ++i) {
        state.tray[i] = randomShape(templates);
        state.trayUsed[i] = false;
    }
    state.selectedIdx = -1;
}

bool allTrayUsed(const GameState& state) {
    return state.trayUsed[0] && state.trayUsed[1] && state.trayUsed[2];
}

bool canPlaceAt(const GameState& state, const BlockShape& shape, int topRow, int leftCol) {
    for (const auto& cell : shape.cells) {
        int r = topRow + cell.dr;
        int c = leftCol + cell.dc;
        if (r < 0 || r >= GRID_SIZE || c < 0 || c >= GRID_SIZE) return false;
        if (state.grid[r][c] != -1) return false;
    }
    return true;
}

bool hasAnyValidMove(const GameState& state) {
    for (int i = 0; i < 3; ++i) {
        if (state.trayUsed[i]) continue;
        for (int r = 0; r < GRID_SIZE; ++r) {
            for (int c = 0; c < GRID_SIZE; ++c) {
                if (canPlaceAt(state, state.tray[i], r, c)) {
                    return true;
                }
            }
        }
    }
    return false;
}

void startNewGame(GameState& state, const AssetPack& assets, const vector<vector<CellOffset>>& templates) {
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            state.grid[r][c] = -1;
        }
    }
    state.score = 0;
    state.combo = 0;
    state.screen = SCREEN_PLAYING;
    state.easterVisible = false;
    state.easterCycleMs = 0;
    state.easterNextIntervalMs = 6000 + static_cast<Uint32>(rand() % 7000);
    refillTray(state, templates);

    if (!state.muted && assets.bgm && !Mix_PlayingMusic()) {
        Mix_PlayMusic(assets.bgm, -1);
    }
}

void updateEasterText(GameState& state, Uint32 dtMs) {
    if (state.screen != SCREEN_PLAYING) {
        state.easterVisible = false;
        return;
    }
    state.easterCycleMs += dtMs;
    if (!state.easterVisible) {
        if (state.easterCycleMs >= state.easterNextIntervalMs) {
            state.easterVisible = true;
            state.easterCycleMs = 0;
            state.easterActiveDurationMs = 2200 + static_cast<Uint32>(rand() % 1800);
        }
    } else {
        if (state.easterCycleMs >= state.easterActiveDurationMs) {
            state.easterVisible = false;
            state.easterCycleMs = 0;
            state.easterNextIntervalMs = 7500 + static_cast<Uint32>(rand() % 8500);
        }
    }
}

void placeBlock(GameState& state, const AssetPack& assets, const vector<vector<CellOffset>>& templates, int slotIdx, int topRow, int leftCol) {
    const BlockShape& shape = state.tray[slotIdx];
    for (const auto& cell : shape.cells) {
        int r = topRow + cell.dr;
        int c = leftCol + cell.dc;
        state.grid[r][c] = shape.colorId;
    }
    state.trayUsed[slotIdx] = true;
    state.selectedIdx = -1;
    state.score += static_cast<int>(shape.cells.size()) * 10;

    playSfx(state, assets.sfxPlace);

    bool fullRow[GRID_SIZE] = {false};
    bool fullCol[GRID_SIZE] = {false};
    int clearedLines = 0;

    for (int r = 0; r < GRID_SIZE; ++r) {
        bool ok = true;
        for (int c = 0; c < GRID_SIZE; ++c) {
            if (state.grid[r][c] == -1) {
                ok = false;
                break;
            }
        }
        if (ok) {
            fullRow[r] = true;
            clearedLines++;
        }
    }

    for (int c = 0; c < GRID_SIZE; ++c) {
        bool ok = true;
        for (int r = 0; r < GRID_SIZE; ++r) {
            if (state.grid[r][c] == -1) {
                ok = false;
                break;
            }
        }
        if (ok) {
            fullCol[c] = true;
            clearedLines++;
        }
    }

    if (clearedLines > 0) {
        state.combo++;
        for (int r = 0; r < GRID_SIZE; ++r) {
            if (fullRow[r]) {
                for (int c = 0; c < GRID_SIZE; ++c) state.grid[r][c] = -1;
            }
        }
        for (int c = 0; c < GRID_SIZE; ++c) {
            if (fullCol[c]) {
                for (int r = 0; r < GRID_SIZE; ++r) state.grid[r][c] = -1;
            }
        }
        state.score += clearedLines * 100 * state.combo;
        playSfx(state, assets.sfxClear);
    } else {
        state.combo = 0;
    }

    if (state.score > state.bestScore) {
        state.bestScore = state.score;
    }

    if (allTrayUsed(state)) {
        refillTray(state, templates);
    }

    if (!hasAnyValidMove(state)) {
        state.screen = SCREEN_GAMEOVER;
        playSfx(state, assets.sfxGameOver);
    }
}

const char* getGlyph5x7(char ch) {
    switch (static_cast<char>(tolower(static_cast<unsigned char>(ch)))) {
        case 'a': return "01110100011000111111100011000110001";
        case 'c': return "01110100011000010000100001000101110";
        case 'd': return "11110100011000110001100011000111110";
        case 'e': return "11111100001000011110100001000011111";
        case 'l': return "10000100001000010000100001000011111";
        case 'n': return "10001110011010110011100011000110001";
        case 'o': return "01110100011000110001100011000101110";
        case 's': return "01111100001000001110000010000111110";
        case 't': return "11111001000010000100001000010000100";
        case 'u': return "10001100011000110001100011000101110";
        case 'v': return "10001100011000110001100010101000100";
        case 'y': return "10001100010101000100001000010000100";
        case '0': return "01110100111010111001100011000101110";
        case '1': return "00100011000010000100001000010001110";
        case '2': return "01110100010000100110010001000011111";
        case '3': return "11110000010000101110000010000111110";
        case '4': return "00010001100101010010111110001000010";
        case '5': return "11111100001111000001000011000101110";
        case '6': return "01110100001111010001100011000101110";
        case '7': return "11111000010001000100010000100001000";
        case '8': return "01110100011000101110100011000101110";
        case '9': return "01110100011000101111000010000101110";
        case ' ':
        default: return "00000000000000000000000000000000000";
    }
}

int measureBitmapTextWidth(const string& text, int scale) {
    if (text.empty()) return 0;
    return static_cast<int>(text.size()) * (6 * scale) - scale;
}

void drawBitmapText(SDL_Renderer* renderer, const string& text, int x, int y, int scale, SDL_Color color, Uint8 alpha = 255) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, alpha);
    for (size_t i = 0; i < text.size(); ++i) {
        const char* glyph = getGlyph5x7(text[i]);
        int gx = x + static_cast<int>(i) * (6 * scale);
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (glyph[r * 5 + c] == '1') {
                    SDL_Rect px = {gx + c * scale, y + r * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &px);
                }
            }
        }
    }
}

void drawTextureOrFallbackButton(
    SDL_Renderer* renderer,
    SDL_Texture* tex,
    const SDL_Rect& rect,
    const string& label,
    SDL_Color fillCol
) {
    if (tex) {
        SDL_RenderCopy(renderer, tex, nullptr, &rect);
        return;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, fillCol.r, fillCol.g, fillCol.b, fillCol.a);
    SDL_RenderFillRect(renderer, &rect);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 220);
    SDL_RenderDrawRect(renderer, &rect);

    int textW = measureBitmapTextWidth(label, 3);
    int tx = rect.x + (rect.w - textW) / 2;
    int ty = rect.y + (rect.h - 21) / 2;
    drawBitmapText(renderer, label, tx, ty, 3, {255, 255, 255, 255}, 255);
}

void drawBlockCell(SDL_Renderer* renderer, const AssetPack& assets, int colorId, int x, int y, int size, Uint8 alpha = 255) {
    SDL_Rect dst = {x, y, size, size};
    if (colorId >= 0 && colorId < static_cast<int>(assets.blockTextures.size()) && assets.blockTextures[colorId]) {
        SDL_Texture* tex = assets.blockTextures[colorId];
        SDL_SetTextureAlphaMod(tex, alpha);
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_SetTextureAlphaMod(tex, 255);
        return;
    }

    SDL_Color col = getPaletteColor(colorId);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, alpha);
    SDL_RenderFillRect(renderer, &dst);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, static_cast<Uint8>((alpha * 90) / 255));
    SDL_Rect hi = {x + 2, y + 2, max(1, size - 4), max(1, size / 5)};
    SDL_RenderFillRect(renderer, &hi);

    SDL_SetRenderDrawColor(renderer, 20, 24, 38, alpha);
    SDL_RenderDrawRect(renderer, &dst);
}

void drawPlayingScene(SDL_Renderer* renderer, const GameState& state, const AssetPack& assets, const UIRects& ui, int mouseX, int mouseY) {
    if (assets.bg) {
        SDL_RenderCopy(renderer, assets.bg, nullptr, nullptr);
    } else {
        SDL_SetRenderDrawColor(renderer, 18, 22, 36, 255);
        SDL_RenderClear(renderer);
    }

    drawBitmapText(renderer, "SCORE", GRID_X, 22, 2, {200, 210, 235, 255}, 220);
    drawBitmapText(renderer, to_string(state.score), GRID_X, 42, 4, {255, 255, 255, 255}, 255);

    drawBitmapText(renderer, "BEST", GRID_X + 185, 22, 2, {255, 215, 64, 255}, 220);
    drawBitmapText(renderer, to_string(state.bestScore), GRID_X + 185, 42, 3, {255, 215, 64, 255}, 255);

    SDL_Texture* soundTex = state.muted ? assets.btnSoundOff : assets.btnSoundOn;
    string soundLabel = state.muted ? "MUTE" : "SFX";
    SDL_Color soundCol = state.muted ? SDL_Color{120, 126, 148, 235} : SDL_Color{46, 213, 115, 235};
    drawTextureOrFallbackButton(renderer, soundTex, ui.soundBtn, soundLabel, soundCol);

    drawTextureOrFallbackButton(renderer, assets.btnPause, ui.pauseBtn, "II", {255, 177, 66, 235});

    // Dòng chữ "duy love cún" nhỏ nhắn, thi thoảng hiện lên ở góc trên lưới
    if (state.easterVisible) {
        Uint8 fadeAlpha = 210;
        if (state.easterCycleMs < 400) {
            fadeAlpha = static_cast<Uint8>((state.easterCycleMs * 210) / 400);
        } else if (state.easterActiveDurationMs > state.easterCycleMs && state.easterActiveDurationMs - state.easterCycleMs < 400) {
            fadeAlpha = static_cast<Uint8>(((state.easterActiveDurationMs - state.easterCycleMs) * 210) / 400);
        }
        string loveMsg = "duy love cun";
        int msgW = measureBitmapTextWidth(loveMsg, 2);
        int pillX = GRID_X + GRID_SIZE * CELL_SIZE - msgW - 18;
        int pillY = GRID_Y - 30;
        SDL_Rect pill = {pillX - 8, pillY - 5, msgW + 16, 23};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 255, 94, 126, static_cast<Uint8>((fadeAlpha * 140) / 210));
        SDL_RenderFillRect(renderer, &pill);
        drawBitmapText(renderer, loveMsg, pillX, pillY, 2, {255, 240, 246, 255}, fadeAlpha);
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_Rect boardBg = {GRID_X - 10, GRID_Y - 10, GRID_SIZE * CELL_SIZE + 20, GRID_SIZE * CELL_SIZE + 20};
    SDL_SetRenderDrawColor(renderer, 12, 15, 26, 210);
    SDL_RenderFillRect(renderer, &boardBg);

    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            int cx = GRID_X + c * CELL_SIZE;
            int cy = GRID_Y + r * CELL_SIZE;
            SDL_Rect slot = {cx + 2, cy + 2, CELL_SIZE - 4, CELL_SIZE - 4};
            SDL_SetRenderDrawColor(renderer, 34, 41, 64, 220);
            SDL_RenderFillRect(renderer, &slot);

            if (state.grid[r][c] != -1) {
                drawBlockCell(renderer, assets, state.grid[r][c], cx + 2, cy + 2, CELL_SIZE - 4, 255);
            }
        }
    }

    if (state.screen == SCREEN_PLAYING && state.selectedIdx != -1 && !state.trayUsed[state.selectedIdx]) {
        const BlockShape& sel = state.tray[state.selectedIdx];
        int hoverCol = (mouseX - GRID_X) / CELL_SIZE;
        int hoverRow = (mouseY - GRID_Y) / CELL_SIZE;
        if (mouseX < GRID_X) hoverCol--;
        if (mouseY < GRID_Y) hoverRow--;

        if (canPlaceAt(state, sel, hoverRow, hoverCol)) {
            for (const auto& cell : sel.cells) {
                int r = hoverRow + cell.dr;
                int c = hoverCol + cell.dc;
                drawBlockCell(renderer, assets, sel.colorId, GRID_X + c * CELL_SIZE + 2, GRID_Y + r * CELL_SIZE + 2, CELL_SIZE - 4, 130);
            }
        }
    }

    for (int i = 0; i < 3; ++i) {
        int slotX = GRID_X + i * (TRAY_SLOT_W + 18);
        SDL_Rect box = {slotX, TRAY_Y, TRAY_SLOT_W, TRAY_SLOT_H};
        SDL_SetRenderDrawColor(renderer, 28, 34, 54, 210);
        SDL_RenderFillRect(renderer, &box);

        if (i == state.selectedIdx) {
            SDL_SetRenderDrawColor(renderer, 255, 215, 64, 255);
            SDL_RenderDrawRect(renderer, &box);
        }

        if (!state.trayUsed[i]) {
            const BlockShape& sh = state.tray[i];
            int minR = sh.cells[0].dr, maxR = sh.cells[0].dr;
            int minC = sh.cells[0].dc, maxC = sh.cells[0].dc;
            for (const auto& cell : sh.cells) {
                minR = min(minR, cell.dr);
                maxR = max(maxR, cell.dr);
                minC = min(minC, cell.dc);
                maxC = max(maxC, cell.dc);
            }
            int shapeW = (maxC - minC + 1) * PREVIEW_CELL;
            int shapeH = (maxR - minR + 1) * PREVIEW_CELL;
            int startX = slotX + (TRAY_SLOT_W - shapeW) / 2;
            int startY = TRAY_Y + (TRAY_SLOT_H - shapeH) / 2;

            for (const auto& cell : sh.cells) {
                int px = startX + (cell.dc - minC) * PREVIEW_CELL;
                int py = startY + (cell.dr - minR) * PREVIEW_CELL;
                drawBlockCell(renderer, assets, sh.colorId, px + 1, py + 1, PREVIEW_CELL - 2, 255);
            }
        }
    }
}

void renderGame(SDL_Renderer* renderer, const GameState& state, const AssetPack& assets, const UIRects& ui, int mouseX, int mouseY) {
    if (state.screen == SCREEN_START) {
        if (assets.startBg) {
            SDL_RenderCopy(renderer, assets.startBg, nullptr, nullptr);
        } else if (assets.bg) {
            SDL_RenderCopy(renderer, assets.bg, nullptr, nullptr);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 12, 16, 28, 165);
            SDL_Rect dim = {0, 0, WINDOW_W, WINDOW_H};
            SDL_RenderFillRect(renderer, &dim);
        } else {
            SDL_SetRenderDrawColor(renderer, 18, 22, 36, 255);
            SDL_RenderClear(renderer);
        }

        if (!assets.startBg) {
            string title = "BLOCK BLAST";
            int tw = measureBitmapTextWidth(title, 5);
            drawBitmapText(renderer, title, (WINDOW_W - tw) / 2, WINDOW_H / 2 - 120, 5, {255, 255, 255, 255}, 255);
        }

        drawTextureOrFallbackButton(renderer, assets.btnStart, ui.startBtn, "START", {46, 213, 115, 245});
        SDL_RenderPresent(renderer);
        return;
    }

    drawPlayingScene(renderer, state, assets, ui, mouseX, mouseY);

    if (state.screen == SCREEN_PAUSED) {
        if (assets.pauseBg) {
            SDL_RenderCopy(renderer, assets.pauseBg, nullptr, nullptr);
        } else {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 10, 12, 20, 195);
            SDL_Rect overlay = {0, 0, WINDOW_W, WINDOW_H};
            SDL_RenderFillRect(renderer, &overlay);
        }

        if (!assets.pauseBg) {
            string pTitle = "PAUSED";
            int pw = measureBitmapTextWidth(pTitle, 4);
            drawBitmapText(renderer, pTitle, (WINDOW_W - pw) / 2, WINDOW_H / 2 - 125, 4, {255, 215, 64, 255}, 255);
        }

        drawTextureOrFallbackButton(renderer, assets.btnResume, ui.resumeBtn, "RESUME", {46, 213, 115, 245});
        drawTextureOrFallbackButton(renderer, assets.btnExit, ui.pauseExitBtn, "EXIT", {255, 94, 126, 245});
    } else if (state.screen == SCREEN_GAMEOVER) {
        if (assets.gameOverBg) {
            SDL_RenderCopy(renderer, assets.gameOverBg, nullptr, nullptr);
        } else {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 10, 12, 20, 205);
            SDL_Rect overlay = {0, 0, WINDOW_W, WINDOW_H};
            SDL_RenderFillRect(renderer, &overlay);
        }

        if (!assets.gameOverBg) {
            string gTitle = "GAME OVER";
            int gw = measureBitmapTextWidth(gTitle, 4);
            drawBitmapText(renderer, gTitle, (WINDOW_W - gw) / 2, WINDOW_H / 2 - 155, 4, {255, 94, 126, 255}, 255);

            string scText = "SCORE " + to_string(state.score);
            int sw = measureBitmapTextWidth(scText, 3);
            drawBitmapText(renderer, scText, (WINDOW_W - sw) / 2, WINDOW_H / 2 - 90, 3, {255, 255, 255, 255}, 255);
        }

        drawTextureOrFallbackButton(renderer, assets.btnRetry, ui.retryBtn, "PLAY AGAIN", {46, 213, 115, 245});
        drawTextureOrFallbackButton(renderer, assets.btnExit, ui.overExitBtn, "EXIT", {255, 94, 126, 245});
    }

    SDL_RenderPresent(renderer);
}


// ============================================================
// QUAN LY GAME LOOP - DUNG CHO CA CODE::BLOCKS VA WEBASSEMBLY
// ============================================================

SDL_Window* gWindow = nullptr;
SDL_Renderer* gRenderer = nullptr;

AssetPack gAssets;
UIRects gUI;
GameState gState;

vector<vector<CellOffset>> gTemplates;

bool gRunning = true;
bool gCleanedUp = false;

int gMouseX = 0;
int gMouseY = 0;

Uint32 gLastTicks = 0;

// Giai phong tai nguyen
void cleanupGame() {
    if (gCleanedUp) return;

    gCleanedUp = true;

    freeAssets(gAssets);

    if (gRenderer) {
        SDL_DestroyRenderer(gRenderer);
        gRenderer = nullptr;
    }

    if (gWindow) {
        SDL_DestroyWindow(gWindow);
        gWindow = nullptr;
    }

    IMG_Quit();
    SDL_Quit();
}

// Mot lan goi gameLoop = mot lan cap nhat game
void gameLoop() {

    // Neu game da yeu cau thoat
    if (!gRunning) {

#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif

        cleanupGame();
        return;
    }

    Uint32 nowTicks = SDL_GetTicks();
    Uint32 dtMs = nowTicks - gLastTicks;
    gLastTicks = nowTicks;

    updateEasterText(gState, dtMs);

    SDL_Event e;

    while (SDL_PollEvent(&e)) {

        if (e.type == SDL_QUIT) {
            gRunning = false;
        }

        else if (e.type == SDL_MOUSEMOTION) {
            gMouseX = e.motion.x;
            gMouseY = e.motion.y;
        }

        else if (e.type == SDL_KEYDOWN) {

            if (e.key.keysym.sym == SDLK_ESCAPE) {

                if (gState.screen == SCREEN_PLAYING) {

                    if (gState.selectedIdx != -1) {
                        gState.selectedIdx = -1;
                    }
                    else {
                        gState.screen = SCREEN_PAUSED;
                    }

                }
                else if (gState.screen == SCREEN_PAUSED) {
                    gState.screen = SCREEN_PLAYING;
                }
            }

            else if (e.key.keysym.sym == SDLK_p) {

                if (gState.screen == SCREEN_PLAYING) {
                    gState.screen = SCREEN_PAUSED;
                }
                else if (gState.screen == SCREEN_PAUSED) {
                    gState.screen = SCREEN_PLAYING;
                }
            }

            else if (e.key.keysym.sym == SDLK_m) {
                toggleMute(gState, gAssets);
            }

            else if (e.key.keysym.sym == SDLK_r &&
                     gState.screen == SCREEN_GAMEOVER) {

                startNewGame(gState, gAssets, gTemplates);
            }
        }

        else if (e.type == SDL_MOUSEBUTTONDOWN) {

            int mx = e.button.x;
            int my = e.button.y;

            // MAN HINH BAT DAU
            if (gState.screen == SCREEN_START) {

                if (e.button.button == SDL_BUTTON_LEFT &&
                    pointInRect(mx, my, gUI.startBtn)) {

                    startNewGame(gState, gAssets, gTemplates);
                }

                continue;
            }

            // MAN HINH TAM DUNG
            if (gState.screen == SCREEN_PAUSED) {

                if (e.button.button == SDL_BUTTON_LEFT) {

                    if (pointInRect(mx, my, gUI.resumeBtn)) {
                        gState.screen = SCREEN_PLAYING;
                    }

                    else if (pointInRect(mx, my, gUI.pauseExitBtn)) {
                        gRunning = false;
                    }
                }

                continue;
            }

            // MAN HINH GAME OVER
            if (gState.screen == SCREEN_GAMEOVER) {

                if (e.button.button == SDL_BUTTON_LEFT) {

                    if (pointInRect(mx, my, gUI.retryBtn)) {
                        startNewGame(gState, gAssets, gTemplates);
                    }

                    else if (pointInRect(mx, my, gUI.overExitBtn)) {
                        gRunning = false;
                    }
                }

                continue;
            }

            // MAN HINH DANG CHOI
            if (gState.screen == SCREEN_PLAYING) {

                if (e.button.button == SDL_BUTTON_LEFT) {

                    if (pointInRect(mx, my, gUI.soundBtn)) {
                        toggleMute(gState, gAssets);
                        continue;
                    }

                    if (pointInRect(mx, my, gUI.pauseBtn)) {
                        gState.screen = SCREEN_PAUSED;
                        gState.selectedIdx = -1;
                        continue;
                    }
                }

                if (e.button.button == SDL_BUTTON_RIGHT) {
                    gState.selectedIdx = -1;
                    continue;
                }

                if (e.button.button == SDL_BUTTON_LEFT) {

                    // Chon khoi trong khay
                    for (int i = 0; i < 3; ++i) {

                        if (gState.trayUsed[i]) continue;

                        int slotX = GRID_X + i * (TRAY_SLOT_W + 18);

                        if (mx >= slotX &&
                            mx <= slotX + TRAY_SLOT_W &&
                            my >= TRAY_Y &&
                            my <= TRAY_Y + TRAY_SLOT_H) {

                            gState.selectedIdx =
                                (gState.selectedIdx == i) ? -1 : i;
                        }
                    }

                    // Dat khoi len bang
                    if (gState.selectedIdx != -1 &&
                        !gState.trayUsed[gState.selectedIdx]) {

                        int col = (mx - GRID_X) / CELL_SIZE;
                        int row = (my - GRID_Y) / CELL_SIZE;

                        if (mx < GRID_X) col--;
                        if (my < GRID_Y) row--;

                        if (canPlaceAt(
                            gState,
                            gState.tray[gState.selectedIdx],
                            row,
                            col
                        )) {

                            placeBlock(
                                gState,
                                gAssets,
                                gTemplates,
                                gState.selectedIdx,
                                row,
                                col
                            );
                        }
                    }
                }
            }
        }
    }

    // Ve khung hinh
    renderGame(
        gRenderer,
        gState,
        gAssets,
        gUI,
        gMouseX,
        gMouseY
    );
}



int main(int argc, char* argv[]) {

    (void)argc;
    (void)argv;

    srand(static_cast<unsigned int>(time(nullptr)));

    // Khoi tao SDL
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        cerr << "SDL_Init failed: " << SDL_GetError() << endl;
        return 1;
    }

    // Khoi tao SDL_image
    int flags = IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);

    cout << "IMG_Init result: " << flags << endl;
    cout << "IMG Error: " << IMG_GetError() << endl;

    if ((flags & IMG_INIT_PNG) == 0) {
        cout << "PNG KHONG DUOC HO TRO!" << endl;
    }

    // Tao cua so
    gWindow = SDL_CreateWindow(
        "Block Blast - C++ SDL2",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        WINDOW_W,
        WINDOW_H,
        SDL_WINDOW_SHOWN
    );

    if (!gWindow) {
        cerr << "Cannot create window: "
             << SDL_GetError() << endl;

        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    // Tao renderer
    gRenderer = SDL_CreateRenderer(
        gWindow,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );

    if (!gRenderer) {

        // Thu tao renderer khong yeu cau tang toc phan cung
        gRenderer = SDL_CreateRenderer(
            gWindow,
            -1,
            SDL_RENDERER_SOFTWARE
        );
    }

    if (!gRenderer) {
        cerr << "Cannot create renderer: "
             << SDL_GetError() << endl;

        SDL_DestroyWindow(gWindow);
        gWindow = nullptr;

        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    // Giu nguyen he toa do game 640 x 820
if (SDL_RenderSetLogicalSize(gRenderer, WINDOW_W, WINDOW_H) < 0) {
    SDL_Log("Cannot set logical size: %s", SDL_GetError());
}

    // Khoi tao tai nguyen game
    initAssets(gRenderer, gAssets);

    // Khoi tao du lieu game
    gTemplates = getShapeTemplates();

    refillTray(gState, gTemplates);

    gRunning = true;
    gCleanedUp = false;

    gMouseX = 0;
    gMouseY = 0;

    gLastTicks = SDL_GetTicks();

    // ========================================================
    // WEBASSEMBLY
    // ========================================================

#ifdef __EMSCRIPTEN__

    // Trinh duyet se tu dong goi gameLoop theo frame
    emscripten_set_main_loop(gameLoop, 0, 1);

#else

    // ========================================================
    // CODE::BLOCKS / WINDOWS
    // ========================================================

    while (gRunning) {
        gameLoop();
    }

    cleanupGame();

#endif

    return 0;
}
