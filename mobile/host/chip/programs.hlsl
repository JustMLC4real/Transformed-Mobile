// The small programs of the chip test (probes.cpp). scripts/chip_programs.py compiles each function that has its kind
// in the line above it.

// vs_3_0
void Place(float2 uv : TEXCOORD0, float3 at : POSITION, out float4 placed : POSITION, out float2 uvOut : TEXCOORD0)
{
	placed = float4(at, 1);
	uvOut = uv;
}

// Each instance beside the one before: its place comes from a stream of its own.
// vs_3_0
void PlaceInstance(float2 uv : TEXCOORD0, float3 at : POSITION, float2 moved : TEXCOORD1, out float4 placed : POSITION,
	out float2 uvOut : TEXCOORD0)
{
	placed = float4(at.xy + moved, at.z, 1);
	uvOut = uv;
}

// Each point goes along with a bone, as in the game's racers and animals.
float4 bones[64] : register(c8);

// vs_3_0
void PlaceSkinned(float2 uv : TEXCOORD0, float3 at : POSITION, float4 bone : BLENDINDICES, out float4 placed : POSITION,
	out float2 uvOut : TEXCOORD0)
{
	placed = float4(at.xy + bones[bone.x].xy, at.z, 1);
	uvOut = uv;
}

float4 colour : register(c0);
float4 other : register(c1); // x: what is clearer than this is cut out
sampler2D picture : register(s0);

// ps_3_0
float4 Plain() : COLOR
{
	return colour;
}

// The same outcome by another program: going from one to the other is what some drivers go wrong at.
// ps_3_0
float4 PlainToo(float2 uv : TEXCOORD0) : COLOR
{
	return saturate(colour + other * uv.x);
}

// As the game's leaves and fences: into two pictures at once, with holes.
// ps_3_0
void CutOut(float2 uv : TEXCOORD0, out float4 first : COLOR0, out float4 second : COLOR1)
{
	clip(tex2D(picture, uv).a - other.x);
	first = colour;
	second = colour.bgra;
}

// ps_3_0
float4 Picture(float2 uv : TEXCOORD0) : COLOR
{
	return tex2D(picture, uv);
}

// The direction of something far away: a half number can't hold the square of its length.
// ps_3_0
half4 Direction(float2 uv : TEXCOORD0) : COLOR
{
	float3 far = float3(uv.x + 300, uv.y + 400, 0);
	half3 direction = normalize(far);
	return half4(direction, 1);
}
