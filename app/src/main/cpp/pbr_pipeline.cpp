#include "pbr_pipeline.h"

namespace misfits {

PbrPipelineSettings PbrPipelineContract::quest3Defaults() {
    return {};
}

const std::string& PbrPipelineContract::vertexShaderSource() {
    static const std::string source = R"(#version 320 es
precision highp float;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUv;

uniform mat4 uViewProjection;
uniform mat4 uLightViewProjection;
uniform mat4 uModel;

out highp vec3 vWorldPosition;
out highp vec3 vNormal;
out mediump vec4 vColor;
out highp vec2 vUv;
out highp vec4 vShadowPosition;

void main() {
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    vWorldPosition = worldPosition.xyz;
    vNormal = normalize(mat3(uModel) * aNormal);
    vColor = aColor;
    vUv = aUv;
    vShadowPosition = uLightViewProjection * worldPosition;
    gl_Position = uViewProjection * worldPosition;
}
)";
    return source;
}

const std::string& PbrPipelineContract::fragmentShaderSource() {
    static const std::string source = R"(#version 320 es
precision highp float;
precision highp sampler2DShadow;

in highp vec3 vWorldPosition;
in highp vec3 vNormal;
in mediump vec4 vColor;
in highp vec2 vUv;
in highp vec4 vShadowPosition;

layout(location = 0) out highp vec4 outHdrColor;

uniform vec3 uCameraPosition;
uniform vec3 uSunDirection;
uniform vec3 uSunRadiance;
uniform sampler2D uBaseColorMap;
uniform sampler2D uNormalMap;
uniform sampler2D uOrmMap;
uniform sampler2D uEmissiveMap;
uniform samplerCube uIrradianceMap;
uniform samplerCube uPrefilteredEnvironmentMap;
uniform sampler2D uBrdfLut;
uniform sampler2DShadow uDirectionalShadowMap;
uniform bool uUseMaterialTextures;
uniform float uClearcoat;
uniform float uClearcoatRoughness;
uniform float uContactAo;
uniform float uWetSurface;

const float PI = 3.14159265359;

float distributionGGX(vec3 normal, vec3 halfway, float roughness) {
    float alpha = roughness * roughness;
    float alpha2 = alpha * alpha;
    float ndh = max(dot(normal, halfway), 0.0);
    float denominator = ndh * ndh * (alpha2 - 1.0) + 1.0;
    return alpha2 / max(PI * denominator * denominator, 0.0001);
}

float geometrySchlickGGX(float ndv, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return ndv / max(ndv * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 normal, vec3 viewDirection, vec3 lightDirection, float roughness) {
    return geometrySchlickGGX(max(dot(normal, viewDirection), 0.0), roughness) *
           geometrySchlickGGX(max(dot(normal, lightDirection), 0.0), roughness);
}

vec3 fresnelSchlick(float cosine, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cosine, 0.0, 1.0), 5.0);
}

vec3 fresnelSchlickRoughness(float cosine, vec3 f0, float roughness) {
    return f0 + (max(vec3(1.0 - roughness), f0) - f0) *
           pow(clamp(1.0 - cosine, 0.0, 1.0), 5.0);
}

vec3 tangentSpaceNormal(vec3 geometricNormal) {
    if (!uUseMaterialTextures) return normalize(geometricNormal);
    vec3 tangentNormal = texture(uNormalMap, vUv).xyz * 2.0 - 1.0;
    vec3 dpdx = dFdx(vWorldPosition);
    vec3 dpdy = dFdy(vWorldPosition);
    vec2 duvdx = dFdx(vUv);
    vec2 duvdy = dFdy(vUv);
    vec3 tangent = normalize(dpdx * duvdy.y - dpdy * duvdx.y);
    vec3 bitangent = normalize(-dpdx * duvdy.x + dpdy * duvdx.x);
    return normalize(mat3(tangent, bitangent, normalize(geometricNormal)) * tangentNormal);
}

float directionalShadow(vec4 lightClipPosition, vec3 normal, vec3 lightDirection) {
    vec3 projected = lightClipPosition.xyz / max(lightClipPosition.w, 0.0001);
    projected = projected * 0.5 + 0.5;
    if (projected.z <= 0.0 || projected.z >= 1.0) return 1.0;
    float bias = max(0.00035 * (1.0 - dot(normal, lightDirection)), 0.00008);
    vec2 texel = 1.0 / vec2(textureSize(uDirectionalShadowMap, 0));
    const vec2 poisson[4] = vec2[](
        vec2(-0.94201624, -0.39906216),
        vec2( 0.94558609, -0.76890725),
        vec2(-0.09418410, -0.92938870),
        vec2( 0.34495938,  0.29387760)
    );
    float visibility = 0.0;
    for (int i = 0; i < 4; ++i) {
        visibility += texture(uDirectionalShadowMap,
                              vec3(projected.xy + poisson[i] * texel * 1.75,
                                   projected.z - bias));
    }
    return visibility * 0.25;
}

void main() {
    vec4 baseSample = uUseMaterialTextures ? texture(uBaseColorMap, vUv) : vec4(1.0);
    vec3 albedo = pow(max(baseSample.rgb * vColor.rgb, vec3(0.0)), vec3(2.2));
    vec3 orm = uUseMaterialTextures ? texture(uOrmMap, vUv).rgb : vec3(1.0, 0.58, 0.15);
    float occlusion = mix(1.0, orm.r, 0.82) * clamp(uContactAo, 0.0, 1.0);
    float roughness = clamp(mix(orm.g, 0.055, uWetSurface), 0.045, 1.0);
    float metallic = clamp(orm.b, 0.0, 1.0);

    vec3 normal = tangentSpaceNormal(vNormal);
    vec3 viewDirection = normalize(uCameraPosition - vWorldPosition);
    vec3 lightDirection = normalize(-uSunDirection);
    vec3 halfway = normalize(viewDirection + lightDirection);
    float ndl = max(dot(normal, lightDirection), 0.0);
    float ndv = max(dot(normal, viewDirection), 0.0);

    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 fresnel = fresnelSchlick(max(dot(halfway, viewDirection), 0.0), f0);
    float distribution = distributionGGX(normal, halfway, roughness);
    float geometry = geometrySmith(normal, viewDirection, lightDirection, roughness);
    vec3 specular = distribution * geometry * fresnel /
                    max(4.0 * ndv * ndl, 0.001);
    vec3 diffuse = (vec3(1.0) - fresnel) * (1.0 - metallic) * albedo / PI;
    float shadow = directionalShadow(vShadowPosition, normal, lightDirection);
    vec3 direct = (diffuse + specular) * uSunRadiance * ndl * shadow;

    vec3 ambientFresnel = fresnelSchlickRoughness(ndv, f0, roughness);
    vec3 irradiance = texture(uIrradianceMap, normal).rgb;
    vec3 iblDiffuse = irradiance * albedo;
    vec3 reflection = reflect(-viewDirection, normal);
    vec3 prefiltered = textureLod(uPrefilteredEnvironmentMap, reflection, roughness * 4.0).rgb;
    vec2 brdf = texture(uBrdfLut, vec2(ndv, roughness)).rg;
    vec3 iblSpecular = prefiltered * (ambientFresnel * brdf.x + brdf.y);
    vec3 ambient = ((vec3(1.0) - ambientFresnel) * (1.0 - metallic) * iblDiffuse +
                    iblSpecular) * occlusion;

    // Secondary clearcoat lobe for holographic visors and polished optics.
    float coatDistribution = distributionGGX(normal, halfway, max(uClearcoatRoughness, 0.045));
    float coatGeometry = geometrySmith(normal, viewDirection, lightDirection,
                                       max(uClearcoatRoughness, 0.045));
    vec3 coatFresnel = fresnelSchlick(max(dot(halfway, viewDirection), 0.0), vec3(0.04));
    vec3 clearcoat = uClearcoat * coatDistribution * coatGeometry * coatFresnel /
                     max(4.0 * ndv * ndl, 0.001) * uSunRadiance * ndl * shadow;

    vec3 emissive = (uUseMaterialTextures ? texture(uEmissiveMap, vUv).rgb : vec3(0.0));
    // Vertex colors above display range intentionally mark neon, tracers and visor channels.
    emissive += max(vColor.rgb - vec3(1.0), vec3(0.0)) * 3.0;
    vec3 hdr = direct + ambient + clearcoat + emissive;
    outHdrColor = vec4(max(hdr, vec3(0.0)), baseSample.a * vColor.a);
}
)";
    return source;
}

const std::string& PbrPipelineContract::shadowVertexShaderSource() {
    static const std::string source = R"(#version 320 es
precision highp float;
layout(location = 0) in vec3 aPosition;
uniform mat4 uLightViewProjection;
uniform mat4 uModel;
void main() {
    gl_Position = uLightViewProjection * uModel * vec4(aPosition, 1.0);
}
)";
    return source;
}

const std::string& PbrPipelineContract::bloomShaderSource() {
    static const std::string source = R"(#version 320 es
precision highp float;
in vec2 vUv;
layout(location = 0) out vec4 outColor;
uniform sampler2D uSource;
uniform vec2 uTexelSize;
uniform float uOffset;
uniform bool uExtract;
void main() {
    vec3 center = texture(uSource, vUv).rgb;
    if (uExtract) {
        float brightness = max(center.r, max(center.g, center.b));
        center *= smoothstep(1.0, 1.35, brightness);
    }
    vec3 sum = center * 4.0;
    sum += texture(uSource, vUv + vec2( uOffset,  uOffset) * uTexelSize).rgb;
    sum += texture(uSource, vUv + vec2(-uOffset,  uOffset) * uTexelSize).rgb;
    sum += texture(uSource, vUv + vec2( uOffset, -uOffset) * uTexelSize).rgb;
    sum += texture(uSource, vUv + vec2(-uOffset, -uOffset) * uTexelSize).rgb;
    outColor = vec4(sum * 0.125, 1.0);
}
)";
    return source;
}

const std::string& PbrPipelineContract::tonemapShaderSource() {
    static const std::string source = R"(#version 320 es
precision highp float;
in vec2 vUv;
layout(location = 0) out vec4 outColor;
uniform sampler2D uHdrScene;
uniform sampler2D uBloom;

vec3 acesFilmic(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) /
                 (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uHdrScene, vUv).rgb + texture(uBloom, vUv).rgb * 0.18;
    vec3 mapped = acesFilmic(hdr);
    outColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
)";
    return source;
}

} // namespace misfits
