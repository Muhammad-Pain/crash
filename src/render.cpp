#include "render.h"
#include "shaders.h"

static RenderTexture2D LoadRT(int w, int h, int format, bool withDepth) {
    RenderTexture2D t = { 0 };
    t.id = rlLoadFramebuffer();
    rlEnableFramebuffer(t.id);
    t.texture.id = rlLoadTexture(NULL, w, h, format, 1);
    t.texture.width = w; t.texture.height = h; t.texture.format = format; t.texture.mipmaps = 1;
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (withDepth) {
        t.depth.id = rlLoadTextureDepth(w, h, true);
        t.depth.width = w; t.depth.height = h; t.depth.format = 19; t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    }
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "Framebuffer %i incomplete", t.id);
    rlDisableFramebuffer();
    SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP);
    return t;
}

static RenderTexture2D LoadShadowRT(int size) {
    RenderTexture2D t = { 0 };
    t.id = rlLoadFramebuffer();
    t.texture.width = size; t.texture.height = size;
    rlEnableFramebuffer(t.id);
    t.depth.id = rlLoadTextureDepth(size, size, false);
    t.depth.width = size; t.depth.height = size; t.depth.format = 19; t.depth.mipmaps = 1;
    rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "Shadow framebuffer incomplete");
    rlDisableFramebuffer();
    return t;
}

static void FreeRT(RenderTexture2D& t) {
    if (t.id) { rlUnloadFramebuffer(t.id); }
    if (t.texture.id) rlUnloadTexture(t.texture.id);
    t = RenderTexture2D{ 0 };
}

static Vector3 Lin(float r, float g, float b) { return { powf(r, 2.2f), powf(g, 2.2f), powf(b, 2.2f) }; }

void Renderer::Init(int width, int height, float waterY) {
    w = width; h = height; waterLevel = waterY;
    lit = LoadShaderFromMemory(VS_LIT, FS_LIT);
    lit.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(lit, "viewPos");
    depth = LoadShaderFromMemory(VS_DEPTH, FS_DEPTH);
    sky = LoadShaderFromMemory(VS_LIT, FS_SKY);
    water = LoadShaderFromMemory(VS_LIT, FS_WATER);
    particle = LoadShaderFromMemory(NULL, FS_PARTICLE);
    bright = LoadShaderFromMemory(NULL, FS_BRIGHT);
    blur = LoadShaderFromMemory(NULL, FS_BLUR);
    composite = LoadShaderFromMemory(NULL, FS_COMPOSITE);
    fxaa = LoadShaderFromMemory(NULL, FS_FXAA);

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

    shadowRT = LoadShadowRT(shadowRes);
    sceneRT = LoadRT(w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    bloom[0] = LoadRT(w / 2, h / 2, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    bloom[1] = LoadRT(w / 2, h / 2, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    bloom[2] = LoadRT(w / 8, h / 8, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    bloom[3] = LoadRT(w / 8, h / 8, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    ldrRT = LoadRT(w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    outRT = LoadRT(w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, true);
}

void Renderer::Unload() {
    Shader* all[] = { &lit, &depth, &sky, &water, &particle, &bright, &blur, &composite, &fxaa };
    for (Shader* s : all) UnloadShader(*s);
    rlUnloadFramebuffer(shadowRT.id); rlUnloadTexture(shadowRT.depth.id);
    FreeRT(sceneRT); for (auto& b : bloom) FreeRT(b); FreeRT(ldrRT); FreeRT(outRT);
    UnloadMesh(skyMesh); UnloadMesh(waterMesh);
    UnloadTexture(white);
}

void Renderer::SetQuality(bool hi) { high = hi; }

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
    int q = high ? 1 : 0;
    float texel = 1.0f / shadowRes;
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
    }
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
    if (high) ShadowPass(items, shadowFocus);
    SetSceneUniforms(cam, time);

    BeginTextureMode(sceneRT);
    ClearBackground(BLACK);
    BeginMode3D(cam);

    // небо
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    DrawMesh(skyMesh, skyMat, MatrixMultiply(MatrixScale(800, 800, 800), MatrixTranslate(cam.position.x, cam.position.y, cam.position.z)));
    rlEnableBackfaceCulling();
    rlEnableDepthMask();

    // непрозрачная геометрия
    rlActiveTextureSlot(10);
    rlEnableTexture(high ? shadowRT.depth.id : white.id);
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
    if (high) {
        float thr = 2.4f;
        Blit(sceneRT.texture, bloom[0], &bright, [&] { SetShaderValue(bright, GetShaderLocation(bright, "threshold"), &thr, SHADER_UNIFORM_FLOAT); });
        int dl = GetShaderLocation(blur, "dir");
        for (int k = 0; k < 2; k++) {
            int a = k * 2, b = k * 2 + 1;
            if (k == 1) Blit(bloom[0].texture, bloom[2], nullptr);
            Vector2 dh = { 1.0f / bloom[a].texture.width, 0 }, dv = { 0, 1.0f / bloom[a].texture.height };
            Blit(bloom[a].texture, bloom[b], &blur, [&] { SetShaderValue(blur, dl, &dh, SHADER_UNIFORM_VEC2); });
            Blit(bloom[b].texture, bloom[a], &blur, [&] { SetShaderValue(blur, dl, &dv, SHADER_UNIFORM_VEC2); });
        }
    }
    {
        int q = high ? 1 : 0;
        float bs = 0.32f, ex = 0.92f;
        Blit(sceneRT.texture, ldrRT, &composite, [&] {
            SetShaderValue(composite, GetShaderLocation(composite, "quality"), &q, SHADER_UNIFORM_INT);
            SetShaderValue(composite, GetShaderLocation(composite, "bloomStrength"), &bs, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "exposure"), &ex, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "boost"), &boost, SHADER_UNIFORM_FLOAT);
            SetShaderValue(composite, GetShaderLocation(composite, "time"), &time, SHADER_UNIFORM_FLOAT);
            SetShaderValueTexture(composite, GetShaderLocation(composite, "bloomTex"), high ? bloom[0].texture : white);
            SetShaderValueTexture(composite, GetShaderLocation(composite, "bloomTex2"), high ? bloom[2].texture : white);
        });
        int en = high ? 1 : 0;
        Vector2 tx = { 1.0f / w, 1.0f / h };
        Blit(ldrRT.texture, outRT, &fxaa, [&] {
            SetShaderValue(fxaa, GetShaderLocation(fxaa, "enabled"), &en, SHADER_UNIFORM_INT);
            SetShaderValue(fxaa, GetShaderLocation(fxaa, "texel"), &tx, SHADER_UNIFORM_VEC2);
        });
    }
}

void Renderer::Present() {
    BeginDrawing();
    ClearBackground(BLACK);
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    float scale = fminf(sw / w, sh / h);
    Rectangle dst = { (sw - w * scale) / 2, (sh - h * scale) / 2, w * scale, h * scale };
    DrawTexturePro(outRT.texture, { 0, 0, (float)w, (float)-h }, dst, { 0, 0 }, 0, WHITE);
    EndDrawing();
}
