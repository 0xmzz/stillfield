#pragma once

// A world-locked, transparent petal field for the Transcendence world.
// The host supplies the eye projection and blends this pass over its sky.
constexpr const char *LOTUS_VS = R"GLSL(#version 300 es
precision highp float;

uniform vec4 eyeQuat; // eye-to-world orientation, xyzw
uniform vec3 eyePos;  // world-space eye position
uniform vec4 bounds;  // tan(left), tan(right), tan(down), tan(up)
uniform float seconds;
uniform float opening;
uniform float flow;
uniform float pulse;
uniform vec4 breath;
uniform float drift;
uniform float weight;

out vec3 vPetal;
out float vAcross;
out float vAlong;
out float vEdge;
out float vLayer;

const int PETALS = 24;
const int SEGMENTS = 40;
const int PETAL_VERTICES = PETALS * SEGMENTS * 6;

vec3 qrotate(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
    int triangle = gl_VertexID / 3;
    int cornerId = gl_VertexID - triangle * 3;
    int quad = triangle / 2;
    int petal = quad / SEGMENTS;
    int segment = quad - petal * SEGMENTS;
    int lower = triangle - (triangle / 2) * 2;
    float u0 = float(segment) / float(SEGMENTS);
    float u1 = float(segment + 1) / float(SEGMENTS);
    float lowerValue = float(lower);
    float firstCorner = 1.0 - step(0.5, float(cornerId));
    float lowerLast = step(0.5, lowerValue) * step(1.5, float(cornerId));
    float fromStart = max(firstCorner, lowerLast);
    // Two independent axes per vertex. Both sides must exist at both ends.
    float side = lower==0 ? (cornerId==2?1.:-1.) : (cornerId==0?-1.:1.);
    float progress = mix(u1, u0, fromStart);

    float stackIndex = float(petal);
    stackIndex -= floor(stackIndex / 3.0) * 3.0;
    float index = float(petal);
    float tau = 6.28318530718;
    float angle = tau * index / float(PETALS)
        + stackIndex * 0.082
        + drift * (0.018 + stackIndex * 0.006)
        + flow * 0.065
        + opening * 0.025;
    // The sculpture faces the seated viewer. A small z offset gives its
    // layered petals real thickness without making it a near-field object.
    vec2 radial = vec2(cos(angle), sin(angle));
    vec2 tangent = vec2(-radial.y, radial.x);

    float unfold = (0.74 + 0.28 * opening+.124*breath.z)*(1.-.134*stackIndex);
    float radius = 0.18 + 3.82 * pow(progress, 0.91);
    radius *= unfold * (1.0 + 0.018 * sin(seconds * 0.43 + index));
    float halfWidth = (0.012 + 0.91 * sin(3.14159265 * progress))
        * (1.0 - 0.18 * progress) * (0.93 + 0.06 * stackIndex);
    float lateral = side * halfWidth;
    lateral += 0.045 * sin(3.14159265 * progress) * sin(index * 2.7 + seconds * 0.31);
    float lift = 0.22 * sin(3.14159265 * progress)
        + 0.11 * sin(6.2831853 * progress + stackIndex * 0.7)
        + 0.10 * opening * sin(3.14159265 * progress);
    float curl = (.26-.164*stackIndex) * progress * progress + .1*opening*sin(progress*3.14159265);
    vec2 bent = radial * cos(curl) + tangent * sin(curl);
    vec2 bentT = -radial * sin(curl) + tangent * cos(curl);

    vec3 world = vec3(0.0, 3.8, -16.0);
    world.xy += bent * radius + bentT * lateral;
    world.y += .18*lift + 0.035 * stackIndex * sin(3.14159265 * progress);
    world.z += 0.95 * cos(3.14159265 * progress) + 0.38 * stackIndex + lift + 0.21*lateral*lateral
        + 0.04 * lateral * sin(angle);
    // Breathing changes aperture and a quiet, non-periodic shimmer. It never
    // moves the camera or creates a sudden scale jump.
    world += vec3(0.0, 0.10 * pulse * sin(seconds * 0.62 + index), 0.0);

    vec3 fromEye = world - eyePos;
    vec3 eye = qrotate(vec4(-eyeQuat.xyz, eyeQuat.w), fromEye);
    float clipW = -eye.z;
    float tx = eye.x / clipW;
    float ty = eye.y / clipW;
    gl_Position = vec4(
        (2.0 * (tx - bounds.x) / (bounds.y - bounds.x) - 1.0) * clipW,
        (2.0 * (ty - bounds.z) / (bounds.w - bounds.z) - 1.0) * clipW,
        clipW - 0.10, clipW);

    vPetal = vec3(
        0.20 + 0.80 * sin(index * 1.73 + stackIndex),
        0.22 + 0.78 * sin(index * 2.11 + 1.7),
        stackIndex / 2.0);
    vAcross = side;
    vAlong = progress;
    vEdge = 1.0 - abs(side);
    vLayer = stackIndex;
}
)GLSL";

constexpr const char *LOTUS_FS = R"GLSL(#version 300 es
precision highp float;

uniform float seconds;
uniform float opening;
uniform float flow;
uniform float pulse;
uniform vec4 breath;
uniform float drift;
uniform float weight;

in vec3 vPetal;
in float vAcross;
in float vAlong;
in float vEdge;
in float vLayer;
layout(location = 0) out vec4 color;

// DISPLAY_COLOR
void main() {
    float edge = smoothstep(0.87, 0.999, abs(vAcross));
    float tip = smoothstep(0.03, 0.22, vAlong)
        * (1.0 - smoothstep(0.78, 1.0, vAlong));
    float veinPhase = vAlong * 2.2 + vAcross * 12.2
        + sin(seconds * 0.08 + vLayer * 1.9 + vAlong*6.)*.6;
    float vein = exp(-abs(sin(veinPhase)) * 7.0);
    float pearl = exp(-vAlong * 7.5) * (0.72 + 0.28 * pulse);
    float spectral = 0.5 + 0.5 * sin(vAlong * 7.0 + vLayer * 2.4
        + vPetal.r * 4.0 + flow * 0.35);

    vec3 amethyst = vec3(0.26, 0.16, 0.54);
    vec3 cyan = vec3(0.27, 0.91, 0.96);
    vec3 rose = vec3(0.98, 0.43, 0.72);
    vec3 opal = mix(mix(amethyst, cyan, spectral), rose, 0.22 * vLayer);
    opal += vec3(0.92, 0.72, 0.36) * (0.12 + 0.20 * vLayer) * vein;
    opal += vec3(0.68, 0.84, 1.0) * pearl * 0.28;
    opal += vec3(1.0, 0.78, 0.38) * smoothstep(0.67, 0.98, abs(vAcross)) * 0.97;
    opal += vec3(1.,.72,.38)*exp(-vAlong*5.)*1.65;
    opal *= 0.94 + 0.18 * opening;
    float thread=exp(-abs(vAlong-.12-.73*breath.z)*9.);
    float shimmer=.5+.5*cos(24.*vAlong+vLayer*2.4-drift*2.2);
    opal+=vec3(.25,.62,.75)*thread*(.68*breath.x+.58*breath.y*shimmer);
    opal+=vec3(.7,.39,.13)*breath.w*(1.-.58*vAlong);

    float alpha = weight * (0.112 + 0.61 * edge + 0.135 * vein
        + 0.37 * pearl + 0.10 * tip + .08*abs(vAcross));
    alpha *= 1.0 - smoothstep(0.982, 1.0, vAlong);
    alpha = clamp(alpha, 0.0, 0.72);
    vec3 rgb = opal * (0.92 + 0.17 * pulse);
    rgb = displayColor(rgb);
    color = vec4(rgb * alpha, alpha);
}
)GLSL";

constexpr int LOTUS_VERTICES = 24 * 40 * 6;
