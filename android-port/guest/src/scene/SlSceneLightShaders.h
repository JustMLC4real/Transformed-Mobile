// The programs for the graphics chip that light the scene, in HLSL. Only SlSceneLightPrograms.cpp includes this one.
//
// Not a byte of the texts may change on its own: the phone has no compiler for them. scripts/shader_variants.py and
// scripts/make_shaders.py compile them beforehand for each setting below, and on the phone they are found by a sum of
// the settings and the text. So what there is to say about the HLSL stands between its pieces.
#pragma once

// clang-format off
namespace
{
	const char kVertex[] = R"hlsl(struct Vertex { float4 pos : POSITION; float4 at : TEXCOORD0; float3 shade : TEXCOORD1; float4 cell : TEXCOORD2; };
Vertex main(Vertex i) { return i; }
)hlsl";

	// The settings:
	//   HALF     1: the program for the shadow at half size, 0: the one for the light
	//   VOLUMES  1: with the ambient light volumes
	//   HEIGHT   1: with the fog near the ground
	//   DAMP     1: only by how much the occlusion and the fog dim what is there already
	//   BROAD    the filter of the shadow. 0: a narrow one; 1: a wide one, each pixel for itself; 2: a wide one, four pixels
	//            together; 3: a wide one at half size (enum class ShadowFilter in SlSceneLightPrograms.h); 4: no shadow;
	//            5: only the first split, blended between its four nearest texels
	//   MATTE    1: without the shine of the sun and of the ambient light
	//   TEST     for measuring, with parts left out or changed. 1: no shadow; 3: a narrower filter; 4: nothing but the
	//            coordinates; 6: whoever looks for itself does so in both splits; 7: no limit on looking together;
	//            8 and 9: less of the filter
	//
	// What the corners give (TEXCOORD0 to 2, MakeCorners in SlSceneLightPass.cpp):
	//   at        the texture coordinate, and the view ray at depth 1
	//   shadeRay  that ray turned into the first split's shadow texture
	//   cell      ... into the light volumes, and its height in the world
	//
	// Where the textures are (enum Stage in SlSceneLightPrograms.h):
	//   s6   halfMap       the shadow at half size, and 1 / the depth it was worked out at
	//   s8   depthMap
	//   s9   shadowMap
	//   s10  glowMap       glow, and how much fog counts
	//   s11  colourMap     colour, and shine
	//   s12  normalMap     normal, and gloss
	//   s13  occlusionMap
	//   s14, s15, s7       the three light volumes
	//
	// The constants (enum Constant in SlSceneLightPrograms.h):
	//   c0   depthTint     far / (far - near), -near * far / (far - near)
	//   c1   sunDirection
	//   c2   sunColour
	//   c3   ambient
	//   c4   fogRange      start, 1 / length, most
	//   c5   fogColour
	//   c6   cellMove      the volumes' coordinates, and the height, of the eye
	//   c9   toWorld       3 of them
	//   c12  diffuseBlend  the engine's own two for the volumes
	//   c13  shineBlend
	//   c14  spheres       the splits' centres and radii
	//   c17  fades         1 / the splits' faded bands: the band between the radius within which a split is unblended and its edge
	//   c18  splitScale    the first split's shadow texture to each split's
	//   c21  splitMove
	//   c27  bias          how much nearer to the sun a point is taken: x * depth ^ z + y; w: 1 when z is 1
	//   c28  shadowSize    of the shadow texture, and 1 / it
	//   c29  weights       1 / the splits' filter reach squared
	//   c30  tint          the occlusion's
	//   c31  fogHeight     the ground fog's: bottom, 1 / height, most
	//   c32  pitches       for a wide filter, how far their groups of four are apart
	//   c33  halfMove      half a pixel, how far off the depth at half size may be, how far apart the half size ones may lie
	//   c34  steepest      the steepest a surface counts to the sun, in the first split's shadow texture
	const char kPixel[] = R"hlsl(#ifndef TEST
#define TEST 0
#endif
#ifndef MATTE
#define MATTE 0
#endif
#ifndef HALF
#define HALF 0
#endif
sampler2D depthMap : register(s8);
sampler2D shadowMap : register(s9);
sampler2D glowMap : register(s10);
sampler2D colourMap : register(s11);
sampler2D normalMap : register(s12);
sampler2D occlusionMap : register(s13);
sampler3D volume0 : register(s14);
sampler3D volume1 : register(s15);
sampler3D volume2 : register(s7);
float4 depthTint : register(c0);
float4 sunDirection : register(c1);
float4 sunColour : register(c2);
float4 ambient : register(c3);
float4 fogRange : register(c4);
float4 fogColour : register(c5);
float4 cellMove : register(c6);
float4 toWorld[3] : register(c9);
float4 diffuseBlend : register(c12);
float4 shineBlend : register(c13);
float4 spheres[3] : register(c14);
float4 fades : register(c17);
float4 splitScale[3] : register(c18);
float4 splitMove[3] : register(c21);
float4 bias : register(c27);
float4 shadowSize : register(c28);
float4 weights : register(c29);
float4 tint : register(c30);
float4 fogHeight : register(c31);
sampler2D halfMap : register(s6);
float4 halfMove : register(c33);
float4 pitches : register(c32);
float4 steepest : register(c34);
)hlsl"
	// ---- What a lit surface has on the shadow map beside a point: its own depth there, or it would shade itself where it
	// lies at a slant to the sun, more by a split with larger texels, and the splits' edges would show. rise: how much the
	// surface's depth changes from texel to texel. A read (Lit) gives four texels: with place the left one above, that on the
	// right of it, the one below, the one below on the right, and itself.
	R"hlsl(float4 Level(float z, float2 where, float2 rise)
{
	return z - dot(where, rise) + rise.x * float4(1, 0, 1, 0) + rise.y * float4(0, 1, 1, 0);
}
half4 Lit(float2 place, float4 level, float2 rise)
{
	return (half4)(tex2Dlod(shadowMap, float4(place * shadowSize.zw, 0, 0)) >= level + dot(place, rise));
}
)hlsl"
	// How the depth goes on over the first split's shadow texture, out of what the pixels beside it have. Nothing at the
	// edge of a thing, where those are of something else.
	R"hlsl(float2 Slope(float3 shadeAt, float away)
{
	float3 x = ddx(shadeAt);
	float3 y = ddy(shadeAt);
	float area = x.x * y.y - x.y * y.x;
	float2 slope = float2(x.z * y.y - y.z * x.y, y.z * x.x - x.z * y.x) / (abs(area) < 1e-20 ? 1e-20 : area);
	return abs(ddx(away)) + abs(ddy(away)) < 0.1 * away ? clamp(slope, -steepest.xy, steepest.xy) : 0;
}
float2 Rise(float2 slope, float3 scale)
{
	return slope * scale.z / scale.xy * shadowSize.zw;
}
)hlsl"
	// ---- How much sun a point gets, by one of the splits: the share of the texels within reach that are farther from the
	// sun than the point, nearer ones counting for more. uvz: the place on the shadow map and the depth there; weight:
	// 1 / the reach squared. One read gives four texels (kReadFour in SlSceneLightPass.cpp).
	//
	// The middle and the corners are read first: all lit or all dark, and the four between them are not looked at. The part
	// after the else is for a reach under two texels: the four nearest each way are all that count.
	R"hlsl(half Shadow(float3 uvz, float2 rise, half weight, bool wide)
{
	float2 where = uvz.xy * shadowSize.xy;
	float4 level = Level(uvz.z, where, rise);
	half lit = 0;
	[branch] if (wide)
	{
		float2 corner = floor(where) - 1.5;
		half3 across = (half3)(corner.x - where.x + float3(0, 2, 4));
		half3 down = (half3)(corner.y - where.y + float3(0, 2, 4));
		half3 left = saturate(1 - across * across * weight);
		half3 top = saturate(1 - down * down * weight);
		across += 1;
		down += 1;
		half3 right = saturate(1 - across * across * weight);
		half3 bottom = saturate(1 - down * down * weight);
		half4 now = Lit(corner + 2, level, rise);
		half seen = dot(now, 1);
		lit = dot(now, half4(right.y * top.y, left.y * bottom.y, right.y * bottom.y, left.y * top.y));
		[unroll] for (int row = 0; row < 3; row += 2)
			[unroll] for (int column = 0; column < 3; column += 2)
			{
				now = Lit(corner + float2(column, row) * 2, level, rise);
				seen += dot(now, 1);
				lit += dot(now, half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
			}
		[branch] if (abs(seen - 10) < 9.5)
		{
			[unroll] for (int i = 0; i < 4; ++i)
			{
				int column = i == 0 ? 0 : i == 1 ? 2 : 1;
				int row = i == 2 ? 0 : i == 3 ? 2 : 1;
				now = Lit(corner + float2(column, row) * 2, level, rise);
				lit += dot(now, half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
			}
			lit /= (dot(left, 1) + dot(right, 1)) * (dot(top, 1) + dot(bottom, 1));
		}
		else
			lit = seen * 0.05;
	}
	else
	{
		float2 corner = floor(where - 0.5) - 0.5;
		half2 across = (half2)(corner.x - where.x + float2(0, 2));
		half2 down = (half2)(corner.y - where.y + float2(0, 2));
		half2 left = saturate(1 - across * across * weight);
		half2 top = saturate(1 - down * down * weight);
		across += 1;
		down += 1;
		half2 right = saturate(1 - across * across * weight);
		half2 bottom = saturate(1 - down * down * weight);
		[unroll] for (int row = 0; row < 2; ++row)
			[unroll] for (int column = 0; column < 2; ++column)
				lit += dot(Lit(corner + float2(column, row) * 2, level, rise),
					half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
		lit /= (left.x + left.y + right.x + right.y) * (top.x + top.y + bottom.x + bottom.y);
	}
	return lit;
}
)hlsl"
	// ---- A wider filter: groups of four texels, whole texels (pitch) apart. Wide has sixteen of them: the corners and the
	// middle are looked at first, and may do. Broad has nine, the middle one the nearest.
	R"hlsl(#if BROAD
half Wide(float3 uvz, float2 rise, half weight, float pitch)
{
#if BROAD != 3 && (TEST == 8 || TEST == 9)
	return saturate(uvz.z + weight + pitch);
#endif
	float2 where = uvz.xy * shadowSize.xy;
	float4 level = Level(uvz.z, where, rise);
	float2 corner = (floor(where / pitch) - 1) * pitch - 0.5;
	// (the corners and the middle first: all lit or all dark, and there is nothing to weigh)
	float4 ends = float4(corner, corner + 3 * pitch);
	half4 now0 = Lit(ends.xy, level, rise);
	half4 now1 = Lit(ends.zy, level, rise);
	half4 now2 = Lit(ends.xw, level, rise);
	half4 now3 = Lit(ends.zw, level, rise);
	half4 now = Lit(floor(where) - 0.5, level, rise);
	half seen = dot(now0 + now1 + now2 + now3 + now, 0.05);
#if BROAD != 3 && TEST == 8
	return seen;
#endif
	[branch] if (abs(seen - 0.5) < 0.48)
	{
		half4 across = (half4)(corner.x - where.x + float4(0, 1, 2, 3) * pitch);
		half4 down = (half4)(corner.y - where.y + float4(0, 1, 2, 3) * pitch);
		half4 left = saturate(1 - across * across * weight);
		half4 top = saturate(1 - down * down * weight);
		across += 1;
		down += 1;
		half4 right = saturate(1 - across * across * weight);
		half4 bottom = saturate(1 - down * down * weight);
		half lit = dot(now0, half4(right.x * top.x, left.x * bottom.x, right.x * bottom.x, left.x * top.x))
			+ dot(now1, half4(right.w * top.x, left.w * bottom.x, right.w * bottom.x, left.w * top.x))
			+ dot(now2, half4(right.x * top.w, left.x * bottom.w, right.x * bottom.w, left.x * top.w))
			+ dot(now3, half4(right.w * top.w, left.w * bottom.w, right.w * bottom.w, left.w * top.w));
		[unroll] for (int i = 0; i < 12; ++i)
		{
			int row = i < 2 ? 0 : i < 6 ? 1 : i < 10 ? 2 : 3;
			int column = i < 2 ? i + 1 : i < 10 ? (i + 2) % 4 : i - 9;
			now = Lit(corner + float2(column, row) * pitch, level, rise);
			lit += dot(now, half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
		}
		seen = lit / ((dot(left, 1) + dot(right, 1)) * (dot(top, 1) + dot(bottom, 1)));
	}
	return seen;
}
half Broad(float3 uvz, float2 rise, half weight, float pitch)
{
#if BROAD != 3 && (TEST == 8 || TEST == 9)
	return saturate(uvz.z + weight + pitch);
#endif
	float2 where = uvz.xy * shadowSize.xy;
	float4 level = Level(uvz.z, where, rise);
	float2 corner = (floor(where / pitch + 0.5) - 1) * pitch - 0.5;
	half3 across = (half3)(corner.x - where.x + float3(0, 1, 2) * pitch);
	half3 down = (half3)(corner.y - where.y + float3(0, 1, 2) * pitch);
	half3 left = saturate(1 - across * across * weight);
	half3 top = saturate(1 - down * down * weight);
	across += 1;
	down += 1;
	half3 right = saturate(1 - across * across * weight);
	half3 bottom = saturate(1 - down * down * weight);
	half4 now = Lit(corner + pitch, level, rise);
	half seen = dot(now, 1);
	half lit = dot(now, half4(right.y * top.y, left.y * bottom.y, right.y * bottom.y, left.y * top.y));
	[unroll] for (int row = 0; row < 3; row += 2)
		[unroll] for (int column = 0; column < 3; column += 2)
		{
			now = Lit(corner + float2(column, row) * pitch, level, rise);
			seen += dot(now, 1);
			lit += dot(now, half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
		}
#if BROAD != 3 && TEST == 8
	return seen * 0.05;
#endif
	[branch] if (abs(seen - 10) < 9.5)
	{
		[unroll] for (int i = 0; i < 4; ++i)
		{
			int column = i == 0 ? 0 : i == 1 ? 2 : 1;
			int row = i == 2 ? 0 : i == 3 ? 2 : 1;
			now = Lit(corner + float2(column, row) * pitch, level, rise);
			lit += dot(now, half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
		}
		return lit / ((dot(left, 1) + dot(right, 1)) * (dot(top, 1) + dot(bottom, 1)));
	}
	return seen * 0.05;
}
#endif
)hlsl"
	// ---- Sixteen groups of four texels, whole texels apart, of which every pixel looks at four: the four pixels of a
	// square have each other's through their differences (ddx, ddy), so together they see all sixteen. Gives the sum and the
	// weight.
	R"hlsl(#define SHAREDLIMIT (TEST == 7 ? 1e9 : 0.06)
#if BROAD == 2
half2 Look(float3 uvz, float2 rise, half weight, float pitch, float2 odd)
{
#if BROAD != 3 && TEST == 8
	return half2(saturate(uvz.z + weight + pitch), 1);
#endif
	float2 where = uvz.xy * shadowSize.xy;
	float4 level = Level(uvz.z, where, rise);
	float2 corner = (floor(where / pitch) - 1 + odd) * pitch - 0.5;
	half2 across = (half2)(corner.x - where.x + float2(0, 2) * pitch);
	half2 down = (half2)(corner.y - where.y + float2(0, 2) * pitch);
	half2 left = saturate(1 - across * across * weight);
	half2 top = saturate(1 - down * down * weight);
	across += 1;
	down += 1;
	half2 right = saturate(1 - across * across * weight);
	half2 bottom = saturate(1 - down * down * weight);
	half lit = 0;
	[unroll] for (int row = 0; row < 2; ++row)
		[unroll] for (int column = 0; column < 2; ++column)
			lit += dot(Lit(corner + float2(column, row) * 2 * pitch, level, rise),
				half4(right[column] * top[row], left[column] * bottom[row], right[column] * bottom[row], left[column] * top[row]));
	return half2(lit, (left.x + left.y + right.x + right.y) * (top.x + top.y + bottom.x + bottom.y));
}
#endif
)hlsl"
	// ---- The whole filter at one point, faded into the next split's. away: the depth.
	R"hlsl(#if BROAD == 3
half Own(float3 position, float3 shadeAt, float2 slope, float away)
{
	half lit = 1;
	float3 to0 = position - spheres[0].xyz, to1 = position - spheres[1].xyz, to2 = position - spheres[2].xyz;
	float3 far = float3(dot(to0, to0), dot(to1, to1), dot(to2, to2));
	float3 radii = float3(spheres[0].w, spheres[1].w, spheres[2].w);
	float3 in3 = far < radii * radii;
	[branch] if (dot(in3, 1) > 0)
	{
		float3 pick = in3.x > 0 ? float3(1, 0, 0) : in3.y > 0 ? float3(0, 1, 0) : float3(0, 0, 1);
		float radius = dot(pick, radii);
		float away2 = dot(pick, far);
		float inside = saturate((radius - sqrt(away2)) * dot(pick, fades.xyz));
		float back = bias.y;
		[branch] if (bias.w > 0)
			back += away * bias.x;
		else
			back += pow(away, bias.z) * bias.x;
#if HALF || TEST == 6
		float3 use = pick;
#else
		// (for the few that look for themselves: the one of the two splits that counts most)
		float3 use = pick.z > 0 || inside >= 0.5 ? pick : float3(0, pick.xy);
#endif
		float3 scale0 = use.x * splitScale[0].xyz + use.y * splitScale[1].xyz + use.z * splitScale[2].xyz;
		float3 in0 = shadeAt * scale0
			+ (use.x * splitMove[0].xyz + use.y * splitMove[1].xyz + use.z * splitMove[2].xyz);
		in0.z -= back;
		lit = Wide(in0, Rise(slope, scale0), dot(use, weights.xyz), dot(use, pitches.xyz));
#if HALF || TEST == 6
		[branch] if (inside < 1)
		{
			half next = 1;
			[branch] if (pick.z == 0)
			{
				float3 scale1 = pick.x * splitScale[1].xyz + pick.y * splitScale[2].xyz;
				float3 in1 = shadeAt * scale1 + (pick.x * splitMove[1].xyz + pick.y * splitMove[2].xyz);
				in1.z -= back;
				next = Wide(in1, Rise(slope, scale1), dot(pick.xy, weights.yz), dot(pick.xy, pitches.yz));
			}
			lit = lerp(next, lit, inside);
		}
#else
		lit = pick.z > 0 ? lerp(1, lit, inside) : lit;
#endif
	}
	return lit;
}
#endif
)hlsl"
	// ---- The program for the half size shadow: for one of each four pixels, and with it 1 / the depth it is for. The
	// latter is 0 where the four lie too far apart on the shadow map.
	R"hlsl(#if HALF
void main(float4 at : TEXCOORD0, float3 shadeRay : TEXCOORD1, float4 cell : TEXCOORD2, out float4 result : COLOR0)
{
	float close = (tex2Dlod(depthMap, float4(at.xy, 0, 0)).x - depthTint.x) / depthTint.y;
	float away = 1 / close;
	float3 position = float3(at.zw * away, -away);
	float3 shadeAt = shadeRay * away;
	float2 apart = abs(ddx(shadeAt.xy)) + abs(ddy(shadeAt.xy));
	float2 slope = Slope(shadeAt, away);
	float3 to0 = position - spheres[0].xyz, to1 = position - spheres[1].xyz;
	float4 split = dot(to0, to0) < spheres[0].w * spheres[0].w ? float4(splitScale[0].xyz, weights.x)
		: dot(to1, to1) < spheres[1].w * spheres[1].w ? float4(splitScale[1].xyz, weights.y) : float4(splitScale[2].xyz, weights.z);
	apart *= abs(split.xy) * shadowSize.xy;
	float most = max(apart.x, apart.y);
	result = 0;
	[branch] if (most * most * split.w <= halfMove.w)
	{
		result = float4(Own(position, shadeAt, slope, away), close, 0, 1);
	}
}
)hlsl"
	// ---- The program for the light.
	R"hlsl(#else
void main(float4 at : TEXCOORD0, float3 shadeRay : TEXCOORD1, float4 cell : TEXCOORD2, float2 pixel : VPOS, out float4 result : COLOR0, out float4 keep : COLOR1)
{
	float away = depthTint.y / (tex2Dlod(depthMap, float4(at.xy, 0, 0)).x - depthTint.x);
	float3 position = float3(at.zw * away, -away);
	float distance = length(position);
	half3 toEye = -position / distance;
	half4 glow = tex2Dlod(glowMap, float4(at.xy, 0, 0));
	half4 colour = tex2Dlod(colourMap, float4(at.xy, 0, 0));
	half4 bump = tex2Dlod(normalMap, float4(at.xy, 0, 0));
	half3 normal = normalize(bump.xyz * 2 - 1);
	half3 paint = colour.rgb * colour.rgb;
)hlsl"
	// the sun
	R"hlsl(	half facing = dot(normal, (half3)sunDirection.xyz);
#if MATTE
	half3 sun = saturate(facing) * paint * (half3)sunColour.rgb;
#else
	half mirrored = saturate(dot(toEye, 2 * facing * normal - (half3)sunDirection.xyz));
	half shine = mirrored >= 1e-4 ? exp2(log2(mirrored) * exp2(10.5 * bump.w)) : 0;
	half3 sun = (saturate(facing) * paint + colour.w * 0.5 / (1.001 - colour.w) * shine) * sunColour.rgb;
#endif
	half lit = 1;
)hlsl"
	// its shadow, four pixels together. Where the four lie far apart on the shadow map, in the distance and across edges,
	// each pixel looks at all sixteen itself
	R"hlsl(#if TEST != 1 && BROAD == 2
	float3 to0 = position - spheres[0].xyz, to1 = position - spheres[1].xyz, to2 = position - spheres[2].xyz;
	float3 far = float3(dot(to0, to0), dot(to1, to1), dot(to2, to2));
	float3 radii = float3(spheres[0].w, spheres[1].w, spheres[2].w);
	float3 in3 = far < radii * radii;
	float3 pick = in3.x > 0 ? float3(1, 0, 0) : in3.y > 0 ? float3(0, 1, 0) : float3(0, 0, 1);
	float3 shadeAt = shadeRay * away;
	float3 scale0 = pick.x * splitScale[0].xyz + pick.y * splitScale[1].xyz + pick.z * splitScale[2].xyz;
	float2 weight = float2(dot(pick, weights.xyz), dot(pick.xy, weights.yz));
	float2 pitch = float2(dot(pick, pitches.xyz), dot(pick.xy, pitches.yz));
	float2 apart = (abs(ddx(shadeAt.xy)) + abs(ddy(shadeAt.xy))) * abs(scale0.xy) * shadowSize.xy;
	float shaded = max(sun.r, max(sun.g, sun.b)) > 0.0005 && dot(in3, 1) > 0;
	float alone = shaded * (max(apart.x, apart.y) * max(apart.x, apart.y) * weight.x > SHAREDLIMIT);
	float2 odd = frac(pixel * 0.5) > 0.25;
	float2 side = 0.5 - odd;
	alone += side.x * ddx(alone);
	alone += side.y * ddy(alone);
	float2 slope = Slope(shadeAt, away);
	float2 sums = 0;
	[branch] if (shaded > 0)
	{
		float radius = dot(pick, radii);
		float away2 = dot(pick, far);
		float inside = saturate((radius - sqrt(away2)) * dot(pick, fades.xyz));
		float back = bias.y;
		[branch] if (bias.w > 0)
			back += away * bias.x;
		else
			back += pow(away, bias.z) * bias.x;
		float3 in0 = shadeAt * scale0 + (pick.x * splitMove[0].xyz + pick.y * splitMove[1].xyz + pick.z * splitMove[2].xyz);
		in0.z -= back;
		float3 scale1 = pick.x * splitScale[1].xyz + pick.y * splitScale[2].xyz;
		float3 in1 = shadeAt * scale1 + (pick.x * splitMove[1].xyz + pick.y * splitMove[2].xyz);
		in1.z -= back;
		[branch] if (alone > 0.1)
			sums = float2(Wide(in0, Rise(slope, scale0), weight.x, pitch.x), 1);
		else
			sums = Look(in0, Rise(slope, scale0), weight.x, pitch.x, odd);
		[branch] if (inside < 1)
		{
			float2 more = sums.y;
			[branch] if (pick.z == 0)
			{
				[branch] if (alone > 0.1)
					more = float2(Wide(in1, Rise(slope, scale1), weight.y, pitch.y), 1);
				else
					more = Look(in1, Rise(slope, scale1), weight.y, pitch.y, odd);
			}
			sums = lerp(more, sums, inside);
		}
	}
	float2 all = sums + side.x * ddx(sums);
	all += side.y * ddy(all);
	sums = alone > 0.1 ? sums : all;
	lit = sums.y > 0.01 ? sums.x / sums.y : 1;
)hlsl"
	// its shadow from the half size one; a pixel for which that isn't good works it out itself
	R"hlsl(#elif BROAD == 3
	float3 shadeAt = shadeRay * away;
	float2 slope = Slope(shadeAt, away);
	[branch] if (max(sun.r, max(sun.g, sun.b)) > 0.0005)
	{
		float2 there = tex2Dlod(halfMap, float4(at.xy - halfMove.xy, 0, 0)).xy;
		lit = there.x;
#if TEST != 8
		[branch] if (abs(there.y * away - 1) > halfMove.z)
			lit = Own(position, shadeAt, slope, away);
#endif
	}
)hlsl"
	// its shadow by one look at the split for the whole world
	R"hlsl(#elif BROAD == 5
	float3 to0 = position - spheres[0].xyz;
	[branch] if (max(sun.r, max(sun.g, sun.b)) > 0.0005 && dot(to0, to0) < spheres[0].w * spheres[0].w)
	{
		float3 in0 = shadeRay * away + splitMove[0].xyz;
		in0.z -= bias.y;
		float2 where = in0.xy * shadowSize.xy;
		float2 corner = floor(where - 0.5) + 0.5;
		half2 right = (half2)(where - corner);
		half2 left = 1 - right;
		half4 now = (half4)(tex2Dlod(shadowMap, float4(corner * shadowSize.zw, 0, 0)) >= in0.z);
		lit = dot(now, half4(right.x * left.y, left.x * right.y, right.x * right.y, left.x * left.y));
	}
)hlsl"
	// its shadow, every pixel for itself
	R"hlsl(#elif TEST != 1 && BROAD != 4
	float3 shadeAt = shadeRay * away;
	float2 slope = Slope(shadeAt, away);
	[branch] if (max(sun.r, max(sun.g, sun.b)) > 0.0005)
	{
		float3 to0 = position - spheres[0].xyz, to1 = position - spheres[1].xyz, to2 = position - spheres[2].xyz;
		float3 far = float3(dot(to0, to0), dot(to1, to1), dot(to2, to2));
		float3 radii = float3(spheres[0].w, spheres[1].w, spheres[2].w);
		float3 in3 = far < radii * radii;
		[branch] if (dot(in3, 1) > 0)
		{
			float3 pick = in3.x > 0 ? float3(1, 0, 0) : in3.y > 0 ? float3(0, 1, 0) : float3(0, 0, 1);
			float radius = dot(pick, radii);
			float away2 = dot(pick, far);
			float inside = saturate((radius - sqrt(away2)) * dot(pick, fades.xyz));
			float back = bias.y;
			[branch] if (bias.w > 0)
				back += away * bias.x;
			else
				back += pow(away, bias.z) * bias.x;
			float3 scale0 = pick.x * splitScale[0].xyz + pick.y * splitScale[1].xyz + pick.z * splitScale[2].xyz;
			float3 in0 = shadeAt * scale0
				+ (pick.x * splitMove[0].xyz + pick.y * splitMove[1].xyz + pick.z * splitMove[2].xyz);
			in0.z -= back;
			float2 rise = Rise(slope, scale0);
#if BROAD
			[branch] if (pick.x * pitches.w > 0)
				lit = Wide(in0, rise, weights.x, pitches.x);
			else
				lit = Broad(in0, rise, dot(pick, weights.xyz), dot(pick, pitches.xyz));
#else
			lit = Shadow(in0, rise, dot(pick, weights.xyz), pick.x > 0 && TEST != 3);
#endif
			[branch] if (inside < 1)
			{
				float next = 1;
				[branch] if (pick.z == 0)
				{
					float3 scale1 = pick.x * splitScale[1].xyz + pick.y * splitScale[2].xyz;
					float3 in1 = shadeAt * scale1 + (pick.x * splitMove[1].xyz + pick.y * splitMove[2].xyz);
					in1.z -= back;
#if BROAD
					next = Broad(in1, Rise(slope, scale1), dot(pick.xy, weights.yz), dot(pick.xy, pitches.yz));
#else
					next = Shadow(in1, Rise(slope, scale1), dot(pick.xy, weights.yz), false);
#endif
				}
				lit = lerp(next, lit, inside);
			}
		}
	}
#endif
	half3 sum = glow.rgb * 0.5 / (1.001 - glow.rgb) + paint * (half3)ambient.rgb + sun * lit;
)hlsl"
	// the ambient light volumes
	R"hlsl(#if VOLUMES
	float4 cellAt = float4(cell.xyz * away + cellMove.xyz, 0);
	half4 a = tex3Dlod(volume0, cellAt);
	half4 b = tex3Dlod(volume1, cellAt);
	half4 c = tex3Dlod(volume2, cellAt);
	half3 up = half3(dot((half3)toWorld[0].xyz, normal), dot((half3)toWorld[1].xyz, normal), dot((half3)toWorld[2].xyz, normal));
	half3 light = max(0, (half3(a.w, b.w, c.w) - a.rgb * up.y - b.rgb * up.z - c.rgb * up.x) * (half3)diffuseBlend.rgb);
	light = lerp(light, light * paint, (half)diffuseBlend.w);
#if MATTE
	sum += light;
#else
	half middle = saturate(dot(normal, normalize(toEye + normal)));
	middle = middle >= 1e-5 ? exp2(log2(middle) * bump.w * shineBlend.w) : exp2(-16.6096401 * bump.w * shineBlend.w);
	sum += light + light * (middle * colour.w) * (half3)shineBlend.rgb;
#endif
#endif
)hlsl"
	// the occlusion and the fog. The fourth channel gets nothing: the original's sun writes 0 there and its other steps
	// pass on what they find, and what is drawn later (lamps, glass) reads it
	R"hlsl(	half seen = tex2Dlod(occlusionMap, float4(at.xy, 0, 0)).x;
	half3 shade = lerp((half3)tint.rgb, 1, seen * seen);
	half fog = saturate((distance - fogRange.x) * fogRange.y) * fogRange.z * glow.w;
#if HEIGHT
	fog = max(fog, (half)(saturate((cell.w * away + cellMove.w - fogHeight.x) * fogHeight.y) * fogHeight.z));
#endif
	shade *= 1 - fog;
	result = float4(sum * shade + fogColour.rgb * fog, 0);
	keep = float4(shade, 1);
#if DAMP
	result = keep;
#endif
#if TEST == 4
	result = keep = at.xyxy;
#endif
}
#endif
)hlsl";
}

// clang-format on
