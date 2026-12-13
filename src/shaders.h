// Турбо Карт — шейдеры GLSL 3.30 (встроены в программу)
#pragma once

static const char* VS_LIT = R"(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;
uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;
out vec3 fragPosition; out vec2 fragTexCoord; out vec4 fragColor; out vec3 fragNormal;
void main(){
    fragPosition = vec3(matModel*vec4(vertexPosition,1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal*vec4(vertexNormal,0.0)));
    gl_Position = mvp*vec4(vertexPosition,1.0);
})";

// Основной материал: солнце + небесный рассеянный свет + мягкие тени (PCF) + блик + ободок + туман
static const char* FS_LIT = R"(#version 330
in vec3 fragPosition; in vec2 fragTexCoord; in vec4 fragColor; in vec3 fragNormal;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyColor; uniform vec3 groundColor;
uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogDensity;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int quality; uniform float specStrength; uniform float emissive; uniform float rimStrength;
out vec4 finalColor;

float ShadowAt(vec2 uv, float z){ return z > texture(shadowMap, uv).r ? 0.0 : 1.0; }
float Shadow(vec3 n, vec3 L){
    vec4 lp = lightVP*vec4(fragPosition + n*0.06, 1.0);
    vec3 p = lp.xyz/lp.w*0.5 + 0.5;
    if (p.x<0.0||p.x>1.0||p.y<0.0||p.y>1.0||p.z>1.0) return 1.0;
    float bias = max(0.0012*(1.0-dot(n,L)), 0.0004);
    float z = p.z - bias;
    float sum = 0.0;
    // 16 выборок по диску Пуассона — мягкий край тени
    vec2 d[16] = vec2[](vec2(-0.94,-0.40),vec2(0.95,-0.77),vec2(-0.09,-0.93),vec2(0.34,0.29),
        vec2(-0.92,0.46),vec2(-0.82,-0.88),vec2(-0.38,0.28),vec2(0.12,-0.13),vec2(0.54,-0.65),
        vec2(0.88,0.37),vec2(-0.54,-0.05),vec2(0.42,0.80),vec2(-0.13,0.67),vec2(0.83,-0.12),
        vec2(-0.66,0.83),vec2(0.17,0.99));
    for (int i=0;i<16;i++) sum += ShadowAt(p.xy + d[i]*shadowTexel*1.8, z);
    float s = sum/16.0;
    // плавно убрать тень на краю карты теней
    vec2 e = abs(p.xy-0.5)*2.0;
    float fade = smoothstep(0.85, 1.0, max(e.x,e.y));
    return mix(s, 1.0, fade);
}

void main(){
    vec4 tex = texture(texture0, fragTexCoord);
    vec4 base = tex*colDiffuse*fragColor;
    vec3 albedo = pow(base.rgb, vec3(2.2));
    vec3 n = normalize(fragNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 L = -sunDir;
    vec3 V = normalize(viewPos - fragPosition);
    float ndl = max(dot(n,L), 0.0);
    vec3 col;
    if (quality == 0) {
        // «простая» графика: ламберт + постоянная подсветка
        col = albedo*(0.75*ndl + 0.35) + albedo*emissive;
        finalColor = vec4(col, base.a);
        return;
    }
    float sh = Shadow(n, L);
    // мягкий «обёрнутый» диффуз — мультяшный вид
    float wrap = max((dot(n,L)+0.25)/1.25, 0.0);
    vec3 amb = mix(groundColor, skyColor, n.y*0.5+0.5);
    // ближе к земле немного темнее (имитация затенения)
    float ao = mix(0.75, 1.0, clamp(n.y*0.5+0.5, 0.0, 1.0));
    col = albedo*(sunColor*wrap*sh + amb*ao);
    vec3 H = normalize(L+V);
    float spec = pow(max(dot(n,H),0.0), 60.0)*specStrength*sh*ndl;
    col += sunColor*spec;
    float fres = pow(1.0 - max(dot(n,V),0.0), 4.0);
    col += skyColor*fres*rimStrength;
    col += albedo*emissive;
    // туман с подсветкой со стороны солнца
    float dist = length(viewPos - fragPosition);
    float fog = 1.0 - exp(-pow(dist*fogDensity, 1.5));
    float sunAmt = pow(max(dot(-V, L), 0.0), 6.0);
    vec3 fc = fogColor + sunColor*0.18*sunAmt;
    col = mix(col, fc, clamp(fog, 0.0, 1.0));
    finalColor = vec4(col, base.a);
})";

// Глубина для карты теней
static const char* VS_DEPTH = R"(#version 330
in vec3 vertexPosition; uniform mat4 mvp;
void main(){ gl_Position = mvp*vec4(vertexPosition,1.0); })";
static const char* FS_DEPTH = R"(#version 330
out vec4 finalColor; void main(){ finalColor = vec4(1.0); })";

// Небо: градиент, солнце, облака
static const char* FS_SKY = R"(#version 330
in vec3 fragPosition; in vec2 fragTexCoord; in vec4 fragColor; in vec3 fragNormal;
uniform vec3 viewPos; uniform vec3 sunDir; uniform vec3 sunColor; uniform float time; uniform int quality;
uniform vec3 zenithColor; uniform vec3 horizonColor;
out vec4 finalColor;
float h2(vec2 p){ return fract(sin(dot(p, vec2(127.1,311.7)))*43758.5453); }
float vn(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
    return mix(mix(h2(i),h2(i+vec2(1,0)),f.x), mix(h2(i+vec2(0,1)),h2(i+vec2(1,1)),f.x), f.y); }
float fbm(vec2 p){ float s=0.0,a=0.5; for(int i=0;i<6;i++){ s+=a*vn(p); p=p*2.03+vec2(1.7,9.2); a*=0.5;} return s; }
void main(){
    vec3 dir = normalize(fragPosition - viewPos);
    float h = dir.y;
    vec3 col = mix(horizonColor, zenithColor, pow(clamp(h,0.0,1.0), 0.45));
    if (h < 0.0) col = mix(horizonColor, horizonColor*0.75, clamp(-h*4.0,0.0,1.0));
    vec3 L = -sunDir;
    float s = max(dot(dir, L), 0.0);
    if (quality == 0) { finalColor = vec4(col, 1.0); return; }
    // облака на «куполе»
    if (h > 0.0) {
        vec2 uv = dir.xz/(h + 0.12)*1.3 + vec2(time*0.006, time*0.002);
        float c = fbm(uv);
        float dens = smoothstep(0.48, 0.78, c);
        float shade = fbm(uv + L.xz*0.08);
        vec3 cloud = mix(vec3(1.0,1.0,1.02), vec3(0.62,0.68,0.80), smoothstep(0.45,0.85, shade));
        cloud += sunColor*0.35*pow(s, 6.0);
        col = mix(col, cloud, dens*smoothstep(0.0, 0.12, h)*0.9);
    }
    col += sunColor*(pow(s, 1500.0)*30.0 + pow(s, 64.0)*0.5 + pow(s, 6.0)*0.12);
    finalColor = vec4(col, 1.0);
})";

// Вода: волны, отражение неба по Френелю, блик солнца
static const char* FS_WATER = R"(#version 330
in vec3 fragPosition; in vec2 fragTexCoord; in vec4 fragColor; in vec3 fragNormal;
uniform vec3 viewPos; uniform vec3 sunDir; uniform vec3 sunColor; uniform float time;
uniform vec3 zenithColor; uniform vec3 horizonColor; uniform vec3 fogColor; uniform float fogDensity; uniform int quality;
out vec4 finalColor;
float h2(vec2 p){ return fract(sin(dot(p, vec2(127.1,311.7)))*43758.5453); }
float vn(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
    return mix(mix(h2(i),h2(i+vec2(1,0)),f.x), mix(h2(i+vec2(0,1)),h2(i+vec2(1,1)),f.x), f.y); }
float wave(vec2 p){ return vn(p*0.25 + vec2(time*0.12, time*0.05))*0.6 + vn(p*0.6 - vec2(time*0.2, -time*0.15))*0.3 + vn(p*1.7+vec2(time*0.4,0.0))*0.1; }
void main(){
    vec2 p = fragPosition.xz;
    float e = 0.15;
    float hx = wave(p+vec2(e,0.0)) - wave(p-vec2(e,0.0));
    float hz = wave(p+vec2(0.0,e)) - wave(p-vec2(0.0,e));
    vec3 n = normalize(vec3(-hx*1.6, 1.0, -hz*1.6));
    vec3 V = normalize(viewPos - fragPosition);
    vec3 L = -sunDir;
    vec3 deep = vec3(0.01, 0.10, 0.16), shallow = vec3(0.02, 0.32, 0.36);
    if (quality == 0) { finalColor = vec4(shallow*1.4, 1.0); return; }
    vec3 R = reflect(-V, n);
    vec3 sky = mix(horizonColor, zenithColor, pow(clamp(R.y,0.0,1.0),0.45));
    float fres = 0.04 + 0.96*pow(1.0 - max(dot(n,V),0.0), 5.0);
    vec3 col = mix(mix(deep, shallow, 0.5 + 0.5*n.y*n.y), sky, fres);
    vec3 H = normalize(L+V);
    col += sunColor*pow(max(dot(n,H),0.0), 400.0)*6.0;
    float dist = length(viewPos - fragPosition);
    float fog = 1.0 - exp(-pow(dist*fogDensity, 1.5));
    col = mix(col, fogColor, clamp(fog,0.0,1.0));
    finalColor = vec4(col, 1.0);
})";

// Частицы: текстура * цвет, перевод в линейное пространство, усиление яркости (для свечения)
static const char* FS_PARTICLE = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform float intensity;
out vec4 finalColor;
void main(){
    vec4 t = texture(texture0, fragTexCoord)*fragColor;
    finalColor = vec4(pow(t.rgb, vec3(2.2))*intensity, t.a);
})";

// Яркие участки для свечения (bloom)
static const char* FS_BRIGHT = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform float threshold;
out vec4 finalColor;
void main(){
    vec3 c = texture(texture0, fragTexCoord).rgb;
    float b = max(c.r, max(c.g, c.b));
    float k = smoothstep(threshold, threshold + 0.6, b);
    finalColor = vec4(min(c*k, vec3(20.0)), 1.0);
})";

// Размытие по Гауссу (раздельное)
static const char* FS_BLUR = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform vec2 dir;
out vec4 finalColor;
void main(){
    float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 c = texture(texture0, fragTexCoord).rgb*w[0];
    for (int i=1;i<5;i++){
        c += texture(texture0, fragTexCoord + dir*float(i)*1.5).rgb*w[i];
        c += texture(texture0, fragTexCoord - dir*float(i)*1.5).rgb*w[i];
    }
    finalColor = vec4(c, 1.0);
})";

// Финальная сборка: свечение, тональная компрессия ACES, цвет, виньетка, эффект скорости
static const char* FS_COMPOSITE = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform sampler2D bloomTex; uniform sampler2D bloomTex2;
uniform float bloomStrength; uniform float exposure; uniform float boost; uniform int quality; uniform float time;
out vec4 finalColor;
vec3 ACES(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0); }
void main(){
    vec2 uv = fragTexCoord;
    if (quality == 0) {
        vec3 c = texture(texture0, uv).rgb;
        finalColor = vec4(pow(clamp(c,0.0,1.0), vec3(1.0/2.2)), 1.0);
        return;
    }
    vec2 center = vec2(0.5, 0.5);
    vec2 toC = uv - center;
    vec3 c;
    if (boost > 0.01) {
        // радиальное размытие + хроматическая аберрация на ускорении
        vec3 acc = vec3(0.0);
        for (int i=0;i<8;i++){
            float k = 1.0 - boost*0.035*float(i)/7.0;
            vec2 u = center + toC*k;
            acc.r += texture(texture0, center + toC*k*(1.0+boost*0.004)).r;
            acc.g += texture(texture0, u).g;
            acc.b += texture(texture0, center + toC*k*(1.0-boost*0.004)).b;
        }
        c = acc/8.0;
    } else c = texture(texture0, uv).rgb;
    vec3 bloom = texture(bloomTex, uv).rgb + texture(bloomTex2, uv).rgb;
    c += bloom*bloomStrength;
    c *= exposure;
    c = ACES(c);
    // насыщенность и контраст — «консольная» сочная картинка
    float l = dot(c, vec3(0.2126,0.7152,0.0722));
    c = mix(vec3(l), c, 1.12);
    c = clamp(c, 0.0, 1.0);
    c = pow(c, vec3(1.0/2.2));
    c = mix(c, c*c*(3.0-2.0*c), 0.25);
    // виньетка
    float v = smoothstep(0.95, 0.35, length(toC*vec2(1.25,1.0)));
    c *= mix(0.72, 1.0, v);
    // лёгкое зерно против полос
    float g = fract(sin(dot(uv*1000.0 + time, vec2(12.9898,78.233)))*43758.5453);
    c += (g - 0.5)/255.0;
    finalColor = vec4(c, 1.0);
})";

// FXAA — сглаживание краёв
static const char* FS_FXAA = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform vec2 texel; uniform int enabled;
out vec4 finalColor;
float lum(vec3 c){ return dot(c, vec3(0.299,0.587,0.114)); }
void main(){
    vec2 uv = fragTexCoord;
    vec3 rgbM = texture(texture0, uv).rgb;
    if (enabled == 0) { finalColor = vec4(rgbM,1.0); return; }
    vec3 rgbNW = texture(texture0, uv + vec2(-1.0,-1.0)*texel).rgb;
    vec3 rgbNE = texture(texture0, uv + vec2( 1.0,-1.0)*texel).rgb;
    vec3 rgbSW = texture(texture0, uv + vec2(-1.0, 1.0)*texel).rgb;
    vec3 rgbSE = texture(texture0, uv + vec2( 1.0, 1.0)*texel).rgb;
    float lNW=lum(rgbNW), lNE=lum(rgbNE), lSW=lum(rgbSW), lSE=lum(rgbSE), lM=lum(rgbM);
    float lMin = min(lM, min(min(lNW,lNE), min(lSW,lSE)));
    float lMax = max(lM, max(max(lNW,lNE), max(lSW,lSE)));
    vec2 dir = vec2(-((lNW+lNE)-(lSW+lSE)), ((lNW+lSW)-(lNE+lSE)));
    float dirReduce = max((lNW+lNE+lSW+lSE)*0.25*0.125, 1.0/128.0);
    float rcp = 1.0/(min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir*rcp, vec2(-8.0), vec2(8.0))*texel;
    vec3 rgbA = 0.5*(texture(texture0, uv + dir*(1.0/3.0-0.5)).rgb + texture(texture0, uv + dir*(2.0/3.0-0.5)).rgb);
    vec3 rgbB = rgbA*0.5 + 0.25*(texture(texture0, uv + dir*-0.5).rgb + texture(texture0, uv + dir*0.5).rgb);
    float lB = lum(rgbB);
    finalColor = vec4((lB < lMin || lB > lMax) ? rgbA : rgbB, 1.0);
})";
