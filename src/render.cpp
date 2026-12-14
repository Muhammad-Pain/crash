#include "render.h"
#include "shaders.h"
#include <cstdlib>
#if defined(PLATFORM_ANDROID)
#include <GLES3/gl3.h>
#else
// GLFW собран внутри raylib; нужен только чтобы получить адрес функции OpenGL
extern "C" void* glfwGetProcAddress(const char* procname);
#if defined(_WIN32) && !defined(_WIN64)
#define TK_APIENTRY __stdcall
#else
#define TK_APIENTRY
#endif
#endif

static Shader LoadSh(const char* vs, const char* fs) {
    std::string h = ShaderHeader();
    std::string v = h + vs, f = h + fs;
    return LoadShaderFromMemory(v.c_str(), f.c_str());
}

static unsigned int LoadDepthTexture(int w, int h);

// withDepth: 1 — буфер глубины, 2 — текстура глубины (её читает проход затенения SSAO)
static RenderTexture2D LoadRT(int w, int h, int format, int withDepth, bool* complete = nullptr) {
    RenderTexture2D t = { 0 };
    t.id = rlLoadFramebuffer();
    rlEnableFramebuffer(t.id);
    t.texture.id = rlLoadTexture(NULL, w, h, format, 1);
    t.texture.width = w; t.texture.height = h; t.texture.format = format; t.texture.mipmaps = 1;
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (withDepth == 1) {
        t.depth.id = rlLoadTextureDepth(w, h, true);
        t.depth.width = w; t.depth.height = h; t.depth.format = 19; t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    } else if (withDepth == 2) {
        t.depth.id = LoadDepthTexture(w, h);
        t.depth.width = w; t.depth.height = h; t.depth.format = 19; t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    bool ok = rlFramebufferComplete(t.id);
    if (!ok) TraceLog(LOG_WARNING, "Framebuffer %i incomplete (format %i)", t.id, format);
    if (complete) *complete = ok;
    rlDisableFramebuffer();
    SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP);
    return t;
}

// текстура глубины для карты теней
static unsigned int LoadDepthTexture(int w, int h) {
#if defined(PLATFORM_ANDROID)
    // OpenGL ES 3.0: явный формат глубины 24 бита, без фильтрации (так требует стандарт)
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
#else
    // raylib просит «любую» глубину, и некоторые драйверы дают 16 бит: тогда на ровной дороге
    // видны полосы. Пересоздаём хранилище текстуры явно с 24 битами.
    unsigned int id = rlLoadTextureDepth(w, h, false);
    typedef void (TK_APIENTRY* TexImage2DFn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
    TexImage2DFn texImage2D = (TexImage2DFn)glfwGetProcAddress("glTexImage2D");
    if (id && texImage2D) {
        rlEnableTexture(id);
        texImage2D(0x0DE1 /*GL_TEXTURE_2D*/, 0, 0x81A6 /*GL_DEPTH_COMPONENT24*/, w, h, 0,
                   0x1902 /*GL_DEPTH_COMPONENT*/, 0x1405 /*GL_UNSIGNED_INT*/, NULL);
        rlDisableTexture();
    }
    return id;
#endif
}

static RenderTexture2D LoadShadowRT(int size) {
    RenderTexture2D t = { 0 };
    t.id = rlLoadFramebuffer();
    t.texture.width = size; t.texture.height = size;
    rlEnableFramebuffer(t.id);
    t.depth.id = LoadDepthTexture(size, size);
    t.depth.width = size; t.depth.height = size; t.depth.format = 19; t.depth.mipmaps = 1;
    rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "Shadow framebuffer incomplete");
    rlDisableFramebuffer();
    return t;
}

static void FreeRT(RenderTexture2D& t) {
    if (t.id) rlUnloadFramebuffer(t.id);
    if (t.texture.id) rlUnloadTexture(t.texture.id);   // глубину raylib удаляет вместе с кадровым буфером
    t = RenderTexture2D{ 0 };
}

static Vector3 Lin(float r, float g, float b) { return { powf(r, 2.2f), powf(g, 2.2f), powf(b, 2.2f) }; }

void Renderer::Init(int outWidth, int outHeight, float waterY) {
    w = outWidth; h = outHeight; waterLevel = waterY;
    lit = LoadSh(VS_LIT, FS_LIT);
    lit.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(lit, "viewPos");
    depth = LoadSh(VS_DEPTH, FS_DEPTH);
    sky = LoadSh(VS_LIT, FS_SKY);
    water = LoadSh(VS_LIT, FS_WATER);
    particle = LoadSh(VS_BASIC, FS_PARTICLE);
    bright = LoadSh(VS_BASIC, FS_BRIGHT);
    blur = LoadSh(VS_BASIC, FS_BLUR);
    shafts = LoadSh(VS_BASIC, FS_SHAFTS);
    ssao = LoadSh(VS_BASIC, FS_SSAO);
    composite = LoadSh(VS_BASIC, FS_COMPOSITE);
    fxaa = LoadSh(VS_BASIC, FS_FXAA);

    litMat = LoadMaterialDefault(); litMat.shader = lit;
    depthMat = LoadMaterialDefault(); depthMat.shader = depth;
    skyMat = LoadMaterialDefault(); skyMat.shader = sky;
    waterMat = LoadMaterialDefault(); waterMat.shader = water;

    Image wi = GenImageColor(4, 4, WHITE);
    white = LoadTextureFromImage(wi);
    UnloadImage(wi);

    litSpec = GetShaderLocation(lit, "specStrength");
    litEmissive = GetShaderLocation(lit, "emissive");
    litRim = GetShaderLocation(lit, "rimStrength");

    skyMesh = GenMeshSphere(1.0f, 24, 32);
    waterMesh = GenMeshPlane(1600, 1600, 1, 1);

    // освещение: тёплое солнце после полудня, сочное голубое небо
    sunDir = Vector3Normalize({ 0.45f, -0.62f, 0.55f });
    sunColor = Vector3Scale(Lin(1.0f, 0.93f, 0.80f), 2.5f);
    skyColor = Vector3Scale(Lin(0.55f, 0.72f, 1.0f), 0.85f);
    groundColor = Vector3Scale(Lin(0.55f, 0.48f, 0.36f), 0.45f);
    zenith = Lin(0.22f, 0.48f, 0.92f);
    horizon = Lin(0.72f, 0.86f, 1.0f);
    fogColor = horizon;

    outRT = LoadRT(w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 0);
    if (getenv("TK_NO_HDR")) hdr = false;   // проверка запасного режима для телефонов без HDR-текстур
    // ближняя плоскость отсечения 0.15 м вместо 0.01: точность глубины в 15 раз выше
    // (меньше мерцания на дальних предметах, чище затенение SSAO)
    rlSetClipPlanes(0.15, 1500.0);
    Configure(GFX_HIGH, 1.0f);
}

void Renderer::CreateSceneTargets() {
    // разрешение 3D-сцены: доля экрана, но не больше 1080 строк (дальше разницы не видно, а телефон греется)
    float s = scale;
    if (h * s > 1080.0f) s = 1080.0f / h;
    rw = (int)fmaxf(320.0f, roundf(w * s));
    rh = (int)fmaxf(180.0f, roundf(h * s));
    int fmt = PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
    if (hdr) {
        bool ok = false;
        sceneRT = LoadRT(rw, rh, fmt, 2, &ok);
        if (!ok) {
            // телефон не умеет рисовать в HDR-текстуру: обычная 8-битная со сжатой яркостью
            FreeRT(sceneRT);
            hdr = false;
            TraceLog(LOG_WARNING, "HDR render targets unsupported, using 8-bit fallback");
        }
    }
    if (!hdr) {
        fmt = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        sceneRT = LoadRT(rw, rh, fmt, 2);
    }
    hdrScale = hdr ? 1.0f : 0.25f;
    bloom[0] = LoadRT(rw / 2, rh / 2, fmt, 0);
    bloom[1] = LoadRT(rw / 2, rh / 2, fmt, 0);
    bloom[2] = LoadRT(rw / 8, rh / 8, fmt, 0);
    bloom[3] = LoadRT(rw / 8, rh / 8, fmt, 0);
    aoRT[0] = LoadRT(rw / 2, rh / 2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 0);
    aoRT[1] = LoadRT(rw / 2, rh / 2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 0);
    ldrRT = LoadRT(rw, rh, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 0);
    targetsReady = true;
}

void Renderer::FreeSceneTargets() {
    if (!targetsReady) return;
    FreeRT(sceneRT); for (auto& b : bloom) FreeRT(b); for (auto& a : aoRT) FreeRT(a); FreeRT(ldrRT);
    targetsReady = false;
}

void Renderer::Configure(int q, float renderScale) {
    q = q < GFX_LOW ? GFX_LOW : q > GFX_HIGH ? GFX_HIGH : q;
    renderScale = Clamp(renderScale, 0.4f, 1.0f);
    bool resize = !targetsReady || fabsf(renderScale - scale) > 0.001f;
    quality = q; high = q > GFX_LOW; scale = renderScale;
    if (resize) { FreeSceneTargets(); CreateSceneTargets(); }
    int sres = q == GFX_HIGH ? 2048 : q == GFX_MEDIUM ? 1024 : 0;
    if (sres != shadowRes) {
        if (shadowRT.id) { rlUnloadFramebuffer(shadowRT.id); rlUnloadTexture(shadowRT.depth.id); shadowRT = RenderTexture2D{ 0 }; }
        shadowRes = sres;
        if (sres > 0) shadowRT = LoadShadowRT(sres);
    }
}

void Renderer::Unload() {
    Shader* all[] = { &lit, &depth, &sky, &water, &particle, &bright, &blur, &shafts, &ssao, &composite, &fxaa };
    for (Shader* s : all) UnloadShader(*s);
    if (shadowRT.id) { rlUnloadFramebuffer(shadowRT.id); rlUnloadTexture(shadowRT.depth.id); }
    FreeSceneTargets(); FreeRT(outRT);
    UnloadMesh(skyMesh); UnloadMesh(waterMesh);
    UnloadTexture(white);
}

void Renderer::ShadowPass(const std::vector<DrawItem>& items, Vector3 focus) {
    // привязка к сетке текселей — тени не «дрожат» при движении камеры
    float texel = shadowSize / shadowRes;
    Vector3 f = { floorf(focus.x / texel) * texel, floorf(focus.y / texel) * texel, floorf(focus.z / texel) * texel };
    Camera3D lc = { 0 };
    lc.position = Vector3Subtract(f, Vector3Scale(sunDir, 300));
    lc.target = f;
    lc.up = { 0, 1, 0 };
    lc.fovy = shadowSize;
    lc.projection = CAMERA_ORTHOGRAPHIC;

    BeginTextureMode(shadowRT);
    rlViewport(0, 0, shadowRes, shadowRes);
    ClearBackground(WHITE);
    BeginMode3D(lc);
    Matrix view = rlGetMatrixModelview();
    Matrix proj = rlGetMatrixProjection();
    for (const DrawItem& it : items) if (it.shadow) DrawMesh(*it.mesh, depthMat, it.xf);
    EndMode3D();
    EndTextureMode();
    lightVP = MatrixMultiply(view, proj);
}

void Renderer::SetSceneUniforms(Camera3D cam, float time) {
    int q = quality;
    float texel = shadowRes > 0 ? 1.0f / shadowRes : 0.0f;
    Shader ss[] = { lit, sky, water };
    for (Shader s : ss) {
        SetShaderValue(s, GetShaderLocation(s, "sunDir"), &sunDir, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "sunColor"), &sunColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "viewPos"), &cam.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "quality"), &q, SHADER_UNIFORM_INT);
        SetShaderValue(s, GetShaderLocation(s, "time"), &time, SHADER_UNIFORM_FLOAT);
        SetShaderValue(s, GetShaderLocation(s, "fogColor"), &fogColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "fogDensity"), &fogDensity, SHADER_UNIFORM_FLOAT);
        SetShaderValue(s, GetShaderLocation(s, "zenithColor"), &zenith, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "horizonColor"), &horizon, SHADER_UNIFORM_VEC3);
        SetShaderValue(s, GetShaderLocation(s, "outScale"), &hdrScale, SHADER_UNIFORM_FLOAT);
    }
    SetShaderValue(particle, GetShaderLocation(particle, "outScale"), &hdrScale, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, GetShaderLocation(lit, "skyColor"), &skyColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, GetShaderLocation(lit, "groundColor"), &groundColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, GetShaderLocation(lit, "shadowTexel"), &texel, SHADER_UNIFORM_FLOAT);
    SetShaderValueMatrix(lit, GetShaderLocation(lit, "lightVP"), lightVP);
    int slot = 10;
    SetShaderValue(lit, GetShaderLocation(lit, "shadowMap"), &slot, SHADER_UNIFORM_INT);
}

static void Blit(Texture2D src, RenderTexture2D dst, Shader* sh, const std::function<void()>& setup = nullptr) {
    BeginTextureMode(dst);
    ClearBackground(BLACK);
    rlDisableColorBlend();
    if (sh) BeginShaderMode(*sh);
    if (setup) setup();
    DrawTexturePro(src, { 0, 0, (float)src.width, (float)-src.height },
                   { 0, 0, (float)dst.texture.width, (float)dst.texture.height }, { 0, 0 }, 0, WHITE);
    if (sh) EndShaderMode();
    rlEnableColorBlend();
    EndTextureMode();
}

void Renderer::RenderFrame(const std::vector<DrawItem>& items, Camera3D cam, Vector3 shadowFocus, float time,
                           float boost, const std::function<void()>& drawParticles) {
    if (quality > GFX_LOW && shadowRT.id) ShadowPass(items, shadowFocus);
    SetSceneUniforms(cam, time);

    BeginTextureMode(sceneRT);
    ClearBackground(BLACK);
    BeginMode3D(cam);

    // небо (без смешивания: в альфа-канал пишется метка «здесь небо»)
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    rlDisableColorBlend();
    DrawMesh(skyMesh, skyMat, MatrixMultiply(MatrixScale(800, 800, 800), MatrixTranslate(cam.position.x, cam.position.y, cam.position.z)));
    rlEnableColorBlend();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();

    // непрозрачная геометрия
    rlActiveTextureSlot(10);
    rlEnableTexture(quality > GFX_LOW && shadowRT.id ? shadowRT.depth.id : white.id);
    rlActiveTextureSlot(0);
    float lastSpec = -1, lastEm = -1, lastRim = -1;
    for (const DrawItem& it : items) {
        if (it.spec != lastSpec) { SetShaderValue(lit, litSpec, &it.spec, SHADER_UNIFORM_FLOAT); lastSpec = it.spec; }
        if (it.emissive != lastEm) { SetShaderValue(lit, litEmissive, &it.emissive, SHADER_UNIFORM_FLOAT); lastEm = it.emissive; }
        if (it.rim != lastRim) { SetShaderValue(lit, litRim, &it.rim, SHADER_UNIFORM_FLOAT); lastRim = it.rim; }
        litMat.maps[MATERIAL_MAP_DIFFUSE].texture = it.tex.id ? it.tex : white;
        litMat.maps[MATERIAL_MAP_DIFFUSE].color = it.col;
        DrawMesh(*it.mesh, litMat, it.xf);
    }
    // вода
    DrawMesh(waterMesh, waterMat, MatrixTranslate(cam.position.x, waterLevel, cam.position.z));

    if (drawParticles) {
        float inten = 1.0f;
        SetShaderValue(particle, GetShaderLocation(particle, "intensity"), &inten, SHADER_UNIFORM_FLOAT);
        drawParticles();
    }
    EndMode3D();
    EndTextureMode();

    // пост-обработка
    bool post = quality > GFX_LOW;
    if (post) {
        float thr = 2.4f;
        Blit(sceneRT.texture, bloom[0], &bright, [&] {
            SetShaderValue(bright, GetShaderLocation(bright, "threshold"), &thr, SHADER_UNIFORM_FLOAT);
            SetShaderValue(bright, GetShaderLocation(bright, "inScale"), &hdrScale, SHADER_UNIFORM_FLOAT);
        });
        int dl = GetShaderLocation(blur, "dir");
        for (int k = 0; k < 2; k++) {
            int a = k * 2, b = k * 2 + 1;
            if (k == 1) Blit(bloom[0].texture, bloom[2], nullptr);
            Vector2 dh = { 1.0f / bloom[a].texture.width, 0 }, dv = { 0, 1.0f / bloom[a].texture.height };
            Blit(bloom[a].texture, bloom[b], &blur, [&] { SetShaderValue(blur, dl, &dh, SHADER_UNIFORM_VEC2); });
            Blit(bloom[b].texture, bloom[a], &blur, [&] { SetShaderValue(blur, dl, &dv, SHADER_UNIFORM_VEC2); });
        }
    }
    // солнечные лучи (только высокая графика): bloom[1] после размытия свободен
    float shaftStrength = 0.0f;
    if (quality == GFX_HIGH) {
        Vector3 L = Vector3Negate(sunDir);
        Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
        float facing = Vector3DotProduct(fwd, L);
        if (facing > 0.05f) {
            Vector2 sp = GetWorldToScreenEx(Vector3Add(cam.position, Vector3Scale(L, 600)), cam, rw, rh);
            Vector2 suv = { sp.x / rw, 1.0f - sp.y / rh };
            shaftStrength = 0.55f * Clamp((facing - 0.05f) / 0.35f, 0, 1);
            Blit(sceneRT.texture, bloom[1], &shafts, [&] {
                SetShaderValue(shafts, GetShaderLocation(shafts, "sunUV"), &suv, SHADER_UNIFORM_VEC2);
                SetShaderValue(shafts, GetShaderLocation(shafts, "inScale"), &hdrScale, SHADER_UNIFORM_FLOAT);
            });
        }
    }
    // затенение SSAO (только высокая графика)
    float aoStrength = 0.0f;
    if (quality == GFX_HIGH && sceneRT.depth.id) {
        Texture2D dt = sceneRT.depth;
        dt.width = rw; dt.height = rh;
        float nz = (float)rlGetCullDistanceNear(), fz = (float)rlGetCullDistanceFar();
        float th = tanf(cam.fovy * DEG2RAD * 0.5f), asp = (float)rw / rh;
        Vector2 dtx = { 1.0f / rw, 1.0f / rh };
        Blit(dt, aoRT[0], &ssao, [&] {
            SetShaderValue(ssao, GetShaderLocation(ssao, "texel"), &dtx, SHADER_UNIFORM_VEC2);
            SetShaderValue(ssao, GetShaderLocation(ssao, "nearZ"), &nz, SHADER_UNIFORM_FLOAT);
            SetShaderValue(ssao, GetShaderLocation(ssao, "farZ"), &fz, SHADER_UNIFORM_FLOAT);
            SetShaderValue(ssao, GetShaderLocation(ssao, "tanHalf"), &th, SHADER_UNIFORM_FLOAT);
            SetShaderValue(ssao, GetShaderLocation(ssao, "aspect"), &asp, SHADER_UNIFORM_FLOAT);
        });
        int dl = GetShaderLocation(blur, "dir");
        Vector2 dh = { 0.9f / aoRT[0].texture.width, 0 }, dv = { 0, 0.9f / aoRT[0].texture.height };
        Blit(aoRT[0].texture, aoRT[1], &blur, [&] { SetShaderValue(blur, dl, &dh, SHADER_UNIFORM_VEC2); });
        Blit(aoRT[1].texture, aoRT[0], &blur, [&] { SetShaderValue(blur, dl, &dv, SHADER_UNIFORM_VEC2); });
        aoStrength = 0.85f;
        if (getenv("TK_AO_DEBUG")) {
            static int n = 0;
            if (n++ == 3) {
                Image im = LoadImageFromTexture(aoRT[0].texture); ExportImage(im, "/tmp/ao_debug.png"); UnloadImage(im);
                Image dm = LoadImageFromTexture(dt); ExportImage(dm, "/tmp/depth_debug.png"); UnloadImage(dm);
            }
        }
    }
    {
        int q = quality;
        float bs = 0.32f, ex = 0.92f;
        float sharpen = quality == GFX_HIGH ? 0.30f + (1.0f - scale) * 0.8f : quality == GFX_MEDIUM ? 0.22f + (1.0f - scale) * 0.6f : 0.0f;
        Vector2 tx = { 1.0f / rw, 1.0f / rh };
        Blit(sceneRT.texture, ldrRT, &composite, [&] {
            SetShaderValue(composite, GetShaderLocation(composite, "quality"), &q, SHADER_UNIFORM_INT);
            SetShaderValue(composite, GetShaderLocation(composite, "bloomStrength"), &bs, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "exposure"), &ex, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "boost"), &boost, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "time"), &time, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "inScale"), &hdrScale, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "texel"), &tx, SHADER_UNIFORM_VEC2);
            SetShaderValue(composite, GetShaderLocation(composite, "sharpen"), &sharpen, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "shaftStrength"), &shaftStrength, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "aoStrength"), &aoStrength, SHADER_UNIFORM_FLOAT);
            SetShaderValueTexture(composite, GetShaderLocation(composite, "bloomTex"), post ? bloom[0].texture : white);
            SetShaderValueTexture(composite, GetShaderLocation(composite, "bloomTex2"), post ? bloom[2].texture : white);
            SetShaderValueTexture(composite, GetShaderLocation(composite, "shaftTex"), shaftStrength > 0 ? bloom[1].texture : white);
            if (aoStrength > 0) SetShaderValueTexture(composite, GetShaderLocation(composite, "aoTex"), aoRT[0].texture);
        });
        int en = post ? 1 : 0;
        Blit(ldrRT.texture, outRT, &fxaa, [&] {
            SetShaderValue(fxaa, GetShaderLocation(fxaa, "enabled"), &en, SHADER_UNIFORM_INT);
            SetShaderValue(fxaa, GetShaderLocation(fxaa, "texel"), &tx, SHADER_UNIFORM_VEC2);
        });
    }
}

void Renderer::SetEnvironment(Vector3 sd, Color sun, float si, Color zc, Color hc, float fog) {
    auto L = [](Color c) { return Lin(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f); };
    sunDir = Vector3Normalize(sd);
    sunColor = Vector3Scale(L(sun), si);
    zenith = L(zc);
    horizon = L(hc);
    Color sk = { (unsigned char)(zc.r + (hc.r - zc.r) * 0.65f), (unsigned char)(zc.g + (hc.g - zc.g) * 0.65f), (unsigned char)(zc.b + (hc.b - zc.b) * 0.65f), 255 };
    skyColor = Vector3Scale(L(sk), 0.85f);
    fogColor = horizon;
    fogDensity = fog;
}

void Renderer::Present() {
    BeginDrawing();
    ClearBackground(BLACK);
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    float sc = fminf(sw / w, sh / h);
    Rectangle dst = { (sw - w * sc) / 2, (sh - h * sc) / 2, w * sc, h * sc };
    DrawTexturePro(outRT.texture, { 0, 0, (float)w, (float)-h }, dst, { 0, 0 }, 0, WHITE);
    EndDrawing();
}
