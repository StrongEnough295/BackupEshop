#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <vector>
#include <string>

#include <switch.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_image.h>
#include <curl/curl.h>
#include <jansson.h>

#define SERVER_BASE "https://backupeshop.onrender.com"
#define CATALOG_URL SERVER_BASE "/api/catalog"

struct AppItem {
    std::string id;
    std::string title;
    std::string developer;
    std::string version;
    std::string category;
    std::string filename;
    std::string icon;
    std::string description;
    SDL_Color bannerColor;
    SDL_Texture* iconTex;
};

struct MemoryStruct {
    char* memory;
    size_t size;
};

struct ProgressContext {
    SDL_Renderer* renderer;
    TTF_Font* fontLarge;
    TTF_Font* fontSmall;
    AppItem item;
    Uint32 lastDrawTick;
    bool darkMode;
};

static size_t WriteMemoryCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t realsize = size * nmemb;
    struct MemoryStruct* mem = (struct MemoryStruct*)userp;
    char* ptr = (char*)realloc(mem->memory, mem->size + realsize + 1);
    if (!ptr) return 0;
    mem->memory = ptr;
    memcpy(&(mem->memory[mem->size]), contents, realsize);
    mem->size += realsize;
    mem->memory[mem->size] = 0;
    return realsize;
}

static size_t WriteFileCallback(void* ptr, size_t size, size_t nmemb, FILE* stream) {
    return fwrite(ptr, size, nmemb, stream);
}

void drawText(SDL_Renderer* renderer, TTF_Font* font, const char* text, int x, int y, SDL_Color color, Uint32 wrapWidth = 0) {
    if (!font || !text || strlen(text) == 0) return;
    SDL_Surface* surf = (wrapWidth > 0)
        ? TTF_RenderUTF8_Blended_Wrapped(font, text, color, wrapWidth)
        : TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_Rect dst = { x, y, surf->w, surf->h };
    SDL_RenderCopy(renderer, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
    SDL_FreeSurface(surf);
}

static int DownloadProgressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    if (!appletMainLoop()) return 1;

    ProgressContext* ctx = (ProgressContext*)clientp;
    Uint32 now = SDL_GetTicks();
    if (now - ctx->lastDrawTick < 80 && dlnow < dltotal) return 0;
    ctx->lastDrawTick = now;

    SDL_Color modalBg = ctx->darkMode ? SDL_Color{ 44, 44, 46, 255 } : SDL_Color{ 255, 255, 255, 255 };
    SDL_Color titleCol = ctx->darkMode ? SDL_Color{ 245, 245, 247, 255 } : SDL_Color{ 45, 45, 45, 255 };
    SDL_Color descCol = ctx->darkMode ? SDL_Color{ 200, 200, 205, 255 } : SDL_Color{ 70, 70, 70, 255 };
    SDL_Color barTrack = ctx->darkMode ? SDL_Color{ 70, 70, 75, 255 } : SDL_Color{ 225, 225, 225, 255 };

    SDL_Rect modal = { 340, 170, 600, 360 };
    SDL_SetRenderDrawColor(ctx->renderer, modalBg.r, modalBg.g, modalBg.b, 255);
    SDL_RenderFillRect(ctx->renderer, &modal);

    drawText(ctx->renderer, ctx->fontLarge, ctx->item.title.c_str(), 370, 200, titleCol);
    drawText(ctx->renderer, ctx->fontSmall, ctx->item.developer.c_str(), 370, 245, { 255, 123, 0, 255 });
    drawText(ctx->renderer, ctx->fontSmall, ctx->item.description.c_str(), 370, 285, descCol, 540);

    float progress = (dltotal > 0) ? (float)dlnow / (float)dltotal : 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    SDL_Rect barBg = { 370, 415, 540, 24 };
    SDL_SetRenderDrawColor(ctx->renderer, barTrack.r, barTrack.g, barTrack.b, 255);
    SDL_RenderFillRect(ctx->renderer, &barBg);

    SDL_Rect barFill = { 370, 415, (int)(540 * progress), 24 };
    SDL_SetRenderDrawColor(ctx->renderer, 255, 123, 0, 255);
    SDL_RenderFillRect(ctx->renderer, &barFill);

    char pctBuf[64];
    if (dltotal > 0) {
        snprintf(pctBuf, sizeof(pctBuf), "Downloading... %d%% (%.2f MB / %.2f MB)",
            (int)(progress * 100.0f),
            (double)dlnow / (1024.0 * 1024.0),
            (double)dltotal / (1024.0 * 1024.0));
    }
    else {
        snprintf(pctBuf, sizeof(pctBuf), "Downloading... %.2f MB", (double)dlnow / (1024.0 * 1024.0));
    }
    drawText(ctx->renderer, ctx->fontSmall, pctBuf, 370, 450, titleCol);

    SDL_RenderPresent(ctx->renderer);
    return 0;
}

Mix_Chunk* createToneChunk(double freq, int durationMs) {
    int sampleRate = 44100;
    int samples = (sampleRate * durationMs) / 1000;
    Sint16* buf = (Sint16*)malloc(samples * sizeof(Sint16));
    for (int i = 0; i < samples; i++) {
        double env = 1.0 - ((double)i / samples);
        buf[i] = (Sint16)(sin(2.0 * M_PI * freq * i / sampleRate) * 6000.0 * env);
    }
    return Mix_QuickLoad_RAW((Uint8*)buf, samples * sizeof(Sint16));
}

SDL_Color parseHexColor(const char* hex) {
    if (!hex || hex[0] != '#' || strlen(hex) < 7) return { 255, 123, 0, 255 };
    unsigned int r, g, b;
    sscanf(hex + 1, "%02x%02x%02x", &r, &g, &b);
    return { (Uint8)r, (Uint8)g, (Uint8)b, 255 };
}

void freeCatalogTextures(std::vector<AppItem>& items) {
    for (auto& item : items) {
        if (item.iconTex) {
            SDL_DestroyTexture(item.iconTex);
            item.iconTex = NULL;
        }
    }
}

SDL_Texture* fetchIconTexture(SDL_Renderer* renderer, const std::string& iconName) {
    if (iconName.empty()) return NULL;

    std::string url = std::string(SERVER_BASE) + "/icons/" + iconName;
    CURL* curl = curl_easy_init();
    if (!curl) return NULL;

    struct MemoryStruct chunk;
    chunk.memory = (char*)malloc(1);
    chunk.size = 0;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemoryCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&chunk);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    SDL_Texture* tex = NULL;
    if (res == CURLE_OK && chunk.size > 0) {
        SDL_RWops* rw = SDL_RWFromConstMem(chunk.memory, chunk.size);
        if (rw) {
            SDL_Surface* surf = IMG_Load_RW(rw, 1);
            if (surf) {
                tex = SDL_CreateTextureFromSurface(renderer, surf);
                SDL_FreeSurface(surf);
            }
        }
    }

    free(chunk.memory);
    return tex;
}

std::vector<AppItem> fetchCatalog(std::string& statusMsg, SDL_Renderer* renderer) {
    std::vector<AppItem> items;
    CURL* curl = curl_easy_init();
    if (!curl) {
        statusMsg = "Failed to initialize CURL";
        return items;
    }

    struct MemoryStruct chunk;
    chunk.memory = (char*)malloc(1);
    chunk.size = 0;

    curl_easy_setopt(curl, CURLOPT_URL, CATALOG_URL);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemoryCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&chunk);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        statusMsg = std::string("Connection Error: ") + curl_easy_strerror(res);
    }
    else {
        json_error_t error;
        json_t* root = json_loads(chunk.memory, 0, &error);
        if (root && json_is_array(root)) {
            size_t index;
            json_t* value;
            json_array_foreach(root, index, value) {
                AppItem item;
                json_t* id = json_object_get(value, "id");
                json_t* t = json_object_get(value, "title");
                json_t* d = json_object_get(value, "developer");
                json_t* v = json_object_get(value, "version");
                json_t* cat = json_object_get(value, "category");
                json_t* fn = json_object_get(value, "filename");
                json_t* ic = json_object_get(value, "icon");
                json_t* desc = json_object_get(value, "description");
                json_t* col = json_object_get(value, "color");

                item.id = json_is_string(id) ? json_string_value(id) : "";
                item.title = json_is_string(t) ? json_string_value(t) : "Unknown";
                item.developer = json_is_string(d) ? json_string_value(d) : "Unknown";
                item.version = json_is_string(v) ? json_string_value(v) : "1.0";
                item.category = json_is_string(cat) ? json_string_value(cat) : "Utilities";
                item.filename = json_is_string(fn) ? json_string_value(fn) : "";
                item.icon = json_is_string(ic) ? json_string_value(ic) : "";
                item.description = json_is_string(desc) ? json_string_value(desc) : "";
                item.bannerColor = json_is_string(col) ? parseHexColor(json_string_value(col)) : SDL_Color{ 255, 123, 0, 255 };
                item.iconTex = fetchIconTexture(renderer, item.icon);

                items.push_back(item);
            }
            json_decref(root);
            statusMsg = "Connected to Backup eShop";
        }
        else {
            statusMsg = "Invalid JSON from server";
        }
    }

    curl_easy_cleanup(curl);
    free(chunk.memory);
    return items;
}

bool downloadNro(const AppItem& item, std::string& dlStatus, SDL_Renderer* renderer, TTF_Font* fontLarge, TTF_Font* fontSmall, bool darkMode) {
    if (item.filename.empty()) {
        dlStatus = "No file listed for this item.";
        return false;
    }

    mkdir("sdmc:/switch", 0777);

    std::string url = std::string(SERVER_BASE) + "/download/" + item.filename;
    std::string outPath = "sdmc:/switch/" + item.filename;

    FILE* fp = fopen(outPath.c_str(), "wb");
    if (!fp) {
        dlStatus = "Failed to open sdmc:/switch/ for writing.";
        return false;
    }

    setvbuf(fp, NULL, _IOFBF, 512 * 1024);

    ProgressContext ctx = { renderer, fontLarge, fontSmall, item, 0, darkMode };

    appletSetAutoSleepDisabled(true);

    CURL* curl = curl_easy_init();
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteFileCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 512L * 1024L);
    curl_easy_setopt(curl, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, DownloadProgressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 1200L);

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);
    fclose(fp);

    appletSetAutoSleepDisabled(false);

    if (res != CURLE_OK || httpCode != 200) {
        remove(outPath.c_str());
        dlStatus = "Download failed (put " + item.filename + " in server downloads/ folder)";
        return false;
    }

    dlStatus = "Installed to sdmc:/switch/" + item.filename + "!";
    return true;
}

int main(int argc, char* argv[]) {
    socketInitializeDefault();
    plInitialize(PlServiceType_User);

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    TTF_Init();
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048);

    Mix_Music* bgm = Mix_LoadMUS("sdmc:/switch/eshop_bgm.mp3");
    if (!bgm) bgm = Mix_LoadMUS("sdmc:/switch/eshop_bgm.wav");
    if (bgm) Mix_PlayMusic(bgm, -1);

    Mix_Chunk* sfxMove = createToneChunk(520.0, 45);
    Mix_Chunk* sfxSelect = createToneChunk(780.0, 80);

    PlFontData fontData;
    plGetSharedFontByType(&fontData, PlSharedFontType_Standard);
    SDL_RWops* rw = SDL_RWFromConstMem(fontData.address, fontData.size);
    TTF_Font* fontLarge = TTF_OpenFontRW(rw, 0, 28);

    SDL_RWops* rwSmall = SDL_RWFromConstMem(fontData.address, fontData.size);
    TTF_Font* fontSmall = TTF_OpenFontRW(rwSmall, 0, 18);

    SDL_Window* window = SDL_CreateWindow("Switcheshop", 0, 0, 1280, 720, 0);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    std::vector<std::string> tabs = { "Featured", "Games", "Utilities", "File Managers", "Save Managers", "HB launchers" };
    int activeTabIdx = 0;
    int focusZone = 0;
    bool darkMode = false;

    float scrollOffset = 0.0f;
    float targetScroll = 0.0f;
    bool isDragging = false;
    int touchStartY = 0;
    float dragStartScroll = 0.0f;

    std::string statusMsg = "Connecting...";
    std::string dlStatus = "";
    std::vector<AppItem> allCatalog = fetchCatalog(statusMsg, renderer);
    int selected = 0;
    bool showDetails = false;
    SDL_Event event;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        if (kDown & HidNpadButton_Plus) break;

        std::vector<AppItem*> visible;
        for (auto& item : allCatalog) {
            if (activeTabIdx == 0 || item.category == tabs[activeTabIdx]) {
                visible.push_back(&item);
            }
        }
        if (visible.empty()) {
            selected = 0;
            if (focusZone == 1) focusZone = 0;
        }
        else if (selected >= (int)visible.size()) {
            selected = (int)visible.size() - 1;
        }

        int totalRows = ((int)visible.size() + 2) / 3;
        float maxScroll = (totalRows > 2) ? (float)((totalRows - 2) * 255) : 0.0f;

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_FINGERDOWN) {
                int tx = (int)(event.tfinger.x * 1280.0f);
                int ty = (int)(event.tfinger.y * 720.0f);
                touchStartY = ty;
                dragStartScroll = targetScroll;
                isDragging = false;

                if (tx >= 1090 && tx <= 1250 && ty >= 30 && ty <= 70) {
                    darkMode = !darkMode;
                    focusZone = 2;
                    if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                }
                else if (!showDetails) {
                    for (size_t t = 0; t < tabs.size(); t++) {
                        int tabY = 110 + (t * 56);
                        if (tx >= 20 && tx <= 230 && ty >= tabY && ty <= tabY + 46) {
                            activeTabIdx = (int)t;
                            selected = 0;
                            focusZone = 0;
                            targetScroll = 0.0f;
                            if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                        }
                    }
                }
                else {
                    if (tx >= 370 && tx <= 600 && ty >= 465 && ty <= 505 && !visible.empty()) {
                        if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                        downloadNro(*visible[selected], dlStatus, renderer, fontLarge, fontSmall, darkMode);
                    }
                    else if ((tx >= 620 && tx <= 800 && ty >= 465 && ty <= 505) ||
                        (tx < 340 || tx > 940 || ty < 170 || ty > 530)) {
                        showDetails = false;
                        if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                    }
                }
            }
            else if (event.type == SDL_FINGERMOTION && !showDetails) {
                int tx = (int)(event.tfinger.x * 1280.0f);
                int ty = (int)(event.tfinger.y * 720.0f);
                if (tx > 250 && abs(ty - touchStartY) > 12) {
                    isDragging = true;
                    targetScroll = dragStartScroll - (float)(ty - touchStartY);
                    if (targetScroll < 0.0f) targetScroll = 0.0f;
                    if (targetScroll > maxScroll) targetScroll = maxScroll;
                }
            }
            else if (event.type == SDL_FINGERUP && !showDetails) {
                if (!isDragging) {
                    int tx = (int)(event.tfinger.x * 1280.0f);
                    int ty = (int)(event.tfinger.y * 720.0f);
                    if (tx > 250 && ty >= 115 && ty <= 660) {
                        for (size_t i = 0; i < visible.size(); i++) {
                            int col = i % 3;
                            int row = i / 3;
                            int cardX = 290 + (col * 315);
                            int cardY = 130 + (row * 255) - (int)scrollOffset;
                            if (tx >= cardX && tx <= cardX + 295 && ty >= cardY && ty <= cardY + 230) {
                                selected = (int)i;
                                focusZone = 1;
                                showDetails = true;
                                dlStatus = "";
                                if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                            }
                        }
                    }
                }
                isDragging = false;
            }
        }

        if (!showDetails) {
            bool movedSelection = false;

            if (focusZone == 0) {
                if ((kDown & HidNpadButton_AnyDown) && activeTabIdx + 1 < (int)tabs.size()) {
                    activeTabIdx++;
                    selected = 0;
                    targetScroll = 0.0f;
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if (kDown & HidNpadButton_AnyUp) {
                    if (activeTabIdx > 0) {
                        activeTabIdx--;
                        selected = 0;
                        targetScroll = 0.0f;
                    }
                    else {
                        focusZone = 2;
                    }
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if (kDown & HidNpadButton_AnyRight) {
                    if (!visible.empty()) {
                        focusZone = 1;
                        selected = 0;
                        movedSelection = true;
                    }
                    else {
                        focusZone = 2;
                    }
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
            }
            else if (focusZone == 1) {
                if (kDown & HidNpadButton_AnyLeft) {
                    if (selected % 3 == 0) {
                        focusZone = 0;
                    }
                    else {
                        selected--;
                        movedSelection = true;
                    }
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if ((kDown & HidNpadButton_AnyRight) && selected + 1 < (int)visible.size()) {
                    selected++;
                    movedSelection = true;
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if ((kDown & HidNpadButton_AnyDown) && selected + 3 < (int)visible.size()) {
                    selected += 3;
                    movedSelection = true;
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if (kDown & HidNpadButton_AnyUp) {
                    if (selected - 3 >= 0) {
                        selected -= 3;
                        movedSelection = true;
                    }
                    else {
                        focusZone = 2;
                    }
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if ((kDown & HidNpadButton_A) && !visible.empty()) {
                    showDetails = true;
                    dlStatus = "";
                    if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                }
            }
            else if (focusZone == 2) {
                if (kDown & HidNpadButton_AnyDown) {
                    if (!visible.empty()) {
                        focusZone = 1;
                        movedSelection = true;
                    }
                    else {
                        focusZone = 0;
                    }
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if (kDown & HidNpadButton_AnyLeft) {
                    focusZone = 0;
                    if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
                }
                else if (kDown & HidNpadButton_A) {
                    darkMode = !darkMode;
                    if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                }
            }

            if (movedSelection && !visible.empty()) {
                int selRow = selected / 3;
                float cardTop = (float)(selRow * 255);
                float cardBottom = cardTop + 230.0f;
                if (cardTop < targetScroll) {
                    targetScroll = cardTop;
                }
                else if (cardBottom > targetScroll + 510.0f) {
                    targetScroll = cardBottom - 510.0f;
                }
                if (targetScroll < 0.0f) targetScroll = 0.0f;
                if (targetScroll > maxScroll) targetScroll = maxScroll;
            }

            if (kDown & HidNpadButton_X) {
                selected = 0;
                focusZone = 0;
                targetScroll = 0.0f;
                scrollOffset = 0.0f;
                visible.clear();
                freeCatalogTextures(allCatalog);
                allCatalog = fetchCatalog(statusMsg, renderer);
                if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
            }
        }
        else {
            if (kDown & HidNpadButton_B) {
                showDetails = false;
                if (sfxMove) Mix_PlayChannel(-1, sfxMove, 0);
            }
            if ((kDown & HidNpadButton_Y) && !visible.empty()) {
                if (sfxSelect) Mix_PlayChannel(-1, sfxSelect, 0);
                downloadNro(*visible[selected], dlStatus, renderer, fontLarge, fontSmall, darkMode);
            }
        }

        scrollOffset += (targetScroll - scrollOffset) * 0.25f;
        if (fabs(targetScroll - scrollOffset) < 0.5f) scrollOffset = targetScroll;

        SDL_Color bgCol = darkMode ? SDL_Color{ 28, 28, 30, 255 } : SDL_Color{ 242, 242, 242, 255 };
        SDL_Color sidebarCol = darkMode ? SDL_Color{ 215, 95, 0, 255 } : SDL_Color{ 255, 123, 0, 255 };
        SDL_Color cardCol = darkMode ? SDL_Color{ 44, 44, 46, 255 } : SDL_Color{ 255, 255, 255, 255 };
        SDL_Color textPrimary = darkMode ? SDL_Color{ 245, 245, 247, 255 } : SDL_Color{ 45, 45, 45, 255 };
        SDL_Color textSecondary = darkMode ? SDL_Color{ 165, 165, 175, 255 } : SDL_Color{ 110, 110, 110, 255 };

        SDL_SetRenderDrawColor(renderer, bgCol.r, bgCol.g, bgCol.b, 255);
        SDL_RenderClear(renderer);

        SDL_Rect sidebar = { 0, 0, 250, 720 };
        SDL_SetRenderDrawColor(renderer, sidebarCol.r, sidebarCol.g, sidebarCol.b, 255);
        SDL_RenderFillRect(renderer, &sidebar);

        drawText(renderer, fontLarge, "Backup eShop", 25, 40, { 255, 255, 255, 255 });

        for (size_t t = 0; t < tabs.size(); t++) {
            int tabY = 110 + (t * 56);
            if ((int)t == activeTabIdx) {
                if (focusZone == 0) {
                    SDL_Rect focusRing = { 15, tabY - 5, 220, 56 };
                    SDL_SetRenderDrawColor(renderer, 0, 195, 227, 255);
                    SDL_RenderFillRect(renderer, &focusRing);
                }
                SDL_Rect activePill = { 20, tabY, 210, 46 };
                SDL_SetRenderDrawColor(renderer, cardCol.r, cardCol.g, cardCol.b, 255);
                SDL_RenderFillRect(renderer, &activePill);
                drawText(renderer, fontSmall, tabs[t].c_str(), 35, tabY + 12, { 255, 123, 0, 255 });
            }
            else {
                drawText(renderer, fontSmall, tabs[t].c_str(), 35, tabY + 12, { 255, 255, 255, 255 });
            }
        }

        drawText(renderer, fontLarge, tabs[activeTabIdx].c_str(), 290, 35, textPrimary);
        drawText(renderer, fontSmall, statusMsg.c_str(), 290, 75, textSecondary);

        if (focusZone == 2) {
            SDL_Rect themeRing = { 1085, 25, 170, 50 };
            SDL_SetRenderDrawColor(renderer, 0, 195, 227, 255);
            SDL_RenderFillRect(renderer, &themeRing);
        }
        SDL_Rect themePill = { 1090, 30, 160, 40 };
        SDL_SetRenderDrawColor(renderer, cardCol.r, cardCol.g, cardCol.b, 255);
        SDL_RenderFillRect(renderer, &themePill);
        drawText(renderer, fontSmall, darkMode ? "Theme: Dark" : "Theme: Light", 1110, 39, textPrimary);

        SDL_Rect gridViewport = { 255, 115, 1020, 545 };
        SDL_RenderSetClipRect(renderer, &gridViewport);

        for (size_t i = 0; i < visible.size(); i++) {
            int col = i % 3;
            int row = i / 3;
            int cardX = 290 + (col * 315);
            int cardY = 130 + (row * 255) - (int)scrollOffset;
            int cardW = 295;
            int cardH = 230;

            if (cardY + cardH < 110 || cardY > 665) continue;

            if (focusZone == 1 && (int)i == selected) {
                SDL_Rect border = { cardX - 5, cardY - 5, cardW + 10, cardH + 10 };
                SDL_SetRenderDrawColor(renderer, 0, 195, 227, 255);
                SDL_RenderFillRect(renderer, &border);
            }

            SDL_Rect card = { cardX, cardY, cardW, cardH };
            SDL_SetRenderDrawColor(renderer, cardCol.r, cardCol.g, cardCol.b, 255);
            SDL_RenderFillRect(renderer, &card);

            SDL_Rect banner = { cardX, cardY, cardW, 130 };
            SDL_SetRenderDrawColor(renderer, visible[i]->bannerColor.r, visible[i]->bannerColor.g, visible[i]->bannerColor.b, 255);
            SDL_RenderFillRect(renderer, &banner);

            if (visible[i]->iconTex) {
                SDL_Rect iconDst = { cardX + (cardW - 104) / 2, cardY + 13, 104, 104 };
                SDL_RenderCopy(renderer, visible[i]->iconTex, NULL, &iconDst);
            }
            else {
                drawText(renderer, fontSmall, visible[i]->title.c_str(), cardX + 15, cardY + 55, { 255, 255, 255, 255 });
            }

            drawText(renderer, fontSmall, visible[i]->title.c_str(), cardX + 15, cardY + 148, textPrimary);

            std::string meta = visible[i]->developer + " - v" + visible[i]->version;
            drawText(renderer, fontSmall, meta.c_str(), cardX + 15, cardY + 183, textSecondary);
        }

        SDL_RenderSetClipRect(renderer, NULL);

        if (maxScroll > 0.0f) {
            int trackX = 1255;
            int trackY = 130;
            int trackH = 510;
            SDL_Rect track = { trackX, trackY, 6, trackH };
            SDL_SetRenderDrawColor(renderer, cardCol.r, cardCol.g, cardCol.b, 255);
            SDL_RenderFillRect(renderer, &track);

            int thumbH = (int)(trackH * (510.0f / (510.0f + maxScroll)));
            if (thumbH < 40) thumbH = 40;
            int thumbY = trackY + (int)((trackH - thumbH) * (scrollOffset / maxScroll));
            SDL_Rect thumb = { trackX, thumbY, 6, thumbH };
            SDL_SetRenderDrawColor(renderer, 255, 123, 0, 255);
            SDL_RenderFillRect(renderer, &thumb);
        }

        if (showDetails && !visible.empty()) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 175);
            SDL_Rect dim = { 0, 0, 1280, 720 };
            SDL_RenderFillRect(renderer, &dim);

            SDL_Rect modal = { 340, 170, 600, 360 };
            SDL_SetRenderDrawColor(renderer, cardCol.r, cardCol.g, cardCol.b, 255);
            SDL_RenderFillRect(renderer, &modal);

            drawText(renderer, fontLarge, visible[selected]->title.c_str(), 370, 200, textPrimary);
            drawText(renderer, fontSmall, visible[selected]->developer.c_str(), 370, 245, { 255, 123, 0, 255 });
            drawText(renderer, fontSmall, visible[selected]->description.c_str(), 370, 285, textSecondary, 540);

            if (!dlStatus.empty()) {
                SDL_Color okCol = darkMode ? SDL_Color{ 50, 215, 110, 255 } : SDL_Color{ 0, 150, 80, 255 };
                drawText(renderer, fontSmall, dlStatus.c_str(), 370, 415, okCol, 540);
            }

            SDL_Rect dlBtn = { 370, 465, 230, 40 };
            SDL_SetRenderDrawColor(renderer, 255, 123, 0, 255);
            SDL_RenderFillRect(renderer, &dlBtn);
            drawText(renderer, fontSmall, "Press [Y] to Download", 385, 474, { 255, 255, 255, 255 });

            drawText(renderer, fontSmall, "Press [B] to Close", 630, 474, textSecondary);
        }

        drawText(renderer, fontSmall, "[D-Pad/Stick] Navigate   [A] Select   [X] Refresh   [+] Exit", 290, 675, textSecondary);

        SDL_RenderPresent(renderer);
    }

    freeCatalogTextures(allCatalog);
    if (bgm) Mix_FreeMusic(bgm);
    if (sfxMove) Mix_FreeChunk(sfxMove);
    if (sfxSelect) Mix_FreeChunk(sfxSelect);
    Mix_CloseAudio();
    TTF_CloseFont(fontLarge);
    TTF_CloseFont(fontSmall);
    TTF_Quit();
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    plExit();
    socketExit();
    return 0;
}
