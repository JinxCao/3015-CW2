#version 460

in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D screenTexture;

uniform float shakeIntensity;
uniform float shakeTime;
uniform float damageFlash;
uniform float chromaticAber;
uniform float vignetteStrength;

void main()
{
    vec2 uv = TexCoords;

    if (shakeIntensity > 0.001) {
        uv.x += sin(shakeTime * 50.0 + uv.y * 10.0) * 0.01 * shakeIntensity;
        uv.y += cos(shakeTime * 40.0 + uv.x * 10.0) * 0.01 * shakeIntensity;
    }

    vec3 color;
    if (chromaticAber > 0.001) {
        float offset = chromaticAber * 0.01;
        color.r = texture(screenTexture, uv + vec2(offset, 0.0)).r;
        color.g = texture(screenTexture, uv).g;
        color.b = texture(screenTexture, uv - vec2(offset, 0.0)).b;
    } else {
        color = texture(screenTexture, uv).rgb;
    }

    if (damageFlash > 0.001) {
        color = mix(color, vec3(0.8, 0.1, 0.1), damageFlash * 0.5);
    }

    if (vignetteStrength > 0.001) {
        float dist = length(TexCoords - vec2(0.5)) * 2.0;
        float vignette = 1.0 - smoothstep(0.5, 1.5, dist) * vignetteStrength;
        color *= vignette;
    }
    
    FragColor = vec4(color, 1.0);
}