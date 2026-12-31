#include "SlSceneLightPass.h"
#include "SlSceneLightPrograms.h"
#include "SlSceneOnePass.h"
#include "SlSceneShortcuts.h"
#include "SlSceneManager/Common/SlSceneCamera.h"
#include "SlSceneManager/Common/SlScenePSSMMaskTask.h"
#include "SlSceneManager/Common/SlScenePSSMTask.h"
#include "SlSceneManager/Common/SlSceneDeferredShadingTask.h"
#include "SlSceneManager/Common/SlSceneSSAOTask.h"
#include "SlSceneManager/Common/SlSceneSSAOFogTask.h"
#include "SlSceneManager/Common/SlSceneManager.h"
#include "SlSceneManager/Common/SlSceneManager.inl"
#include "SlSceneManager/Common/SlSceneLight.h"
#include "SlGI/Common/SlGIDeferredShadingTask.h"
#include "SlRender/Common/SlTexture.h"
#include "SlRender/Common/SlTexture.inl"
#include "SlRender/PcDx9/SlTexture_Platform.h"
#include "SlRender/PcDx9/SlRenderContext.h"
#include "SlRender/PcDx9/SlRenderer_Platform.h"
#include "SlRender/PcDx9/SlMaterialRegistration_Platform.h"
#include "SlRender/Common/SlRenderer.h"
#include "SlRender/Common/SlRenderStateManager.h"
#include "SlRender/Common/SlRenderTarget.h"
#include "SlRender/Common/SlMaterial2.h"
#include "SlRender/Common/SlDisplay.h"
#include "SlRender/Common/SlLight.h"
#include "SlModel/Common/SlCamera.h"
#include "SlModel/Common/SlModelLibrary.h"
#include "SlMaths/Common/SlMatrix4.h"
#include "SlMaths/Common/SlMatrix4Helpers.h"
#include "SlMaths/Common/SlSimd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" unsigned int h_BlendsTwo(); // host/d3d9/d3d9.cpp

namespace
{
	using namespace OnePass;

	bool s_hasShine = true;

	// ---- values of D3DSAMP_MIPMAPLODBIAS that are orders to the port's Direct3D 9 (third_party/dxvk, d3d9_device.cpp)

	const DWORD kReadFour = MAKEFOURCC('G', 'E', 'T', '4'); // one read of this stage gives four texels
	const DWORD kReadOne = MAKEFOURCC('G', 'E', 'T', '1');

	// ---- the state of Direct3D for the two things that are drawn here

	// The light is drawn at the far end: where nothing has been drawn there is only the sky to come, and no light to
	// work out. What is there already is scaled by the occlusion and the fog (SRCCOLOR2; ScaleApart does without it).
	const struct
	{
		D3DRENDERSTATETYPE state;
		DWORD forLight, forHalfShadow;
	} kStates[] = {
		{D3DRS_ZENABLE, D3DZB_TRUE, D3DZB_FALSE},
		{D3DRS_ZWRITEENABLE, FALSE, FALSE},
		{D3DRS_STENCILENABLE, FALSE, FALSE},
		{D3DRS_ALPHATESTENABLE, FALSE, FALSE},
		{D3DRS_ALPHABLENDENABLE, TRUE, FALSE},
		{D3DRS_SRCBLEND, D3DBLEND_ONE, D3DBLEND_ONE},
		{D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR2, D3DBLEND_ZERO},
		{D3DRS_BLENDOP, D3DBLENDOP_ADD, D3DBLENDOP_ADD},
		{D3DRS_CULLMODE, D3DCULL_NONE, D3DCULL_NONE},
		{D3DRS_FILLMODE, D3DFILL_SOLID, D3DFILL_SOLID},
		{D3DRS_COLORWRITEENABLE, 0xF, 0xF},
		{D3DRS_SRGBWRITEENABLE, FALSE, FALSE},
		{D3DRS_ZFUNC, D3DCMP_GREATER, D3DCMP_ALWAYS},
	};

	const unsigned int kStateCount = sizeof(kStates) / sizeof(kStates[0]);

	// Puts the state for the shadow at half size, and what there was back at the end.
	class HalfShadowState
	{
	public:
		explicit HalfShadowState(IDirect3DDevice9* device) : m_device(device)
		{
			for (unsigned int i = 0; i < kStateCount; ++i)
			{
				device->GetRenderState(kStates[i].state, &m_before[i]);
				device->SetRenderState(kStates[i].state, kStates[i].forHalfShadow);
			}
			device->GetRenderState(D3DRS_SCISSORTESTENABLE, &m_scissorBefore);
			device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		}

		~HalfShadowState()
		{
			for (unsigned int i = 0; i < kStateCount; ++i)
			{
				m_device->SetRenderState(kStates[i].state, m_before[i]);
			}
			m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, m_scissorBefore);
		}

	private:
		IDirect3DDevice9* m_device;
		DWORD m_before[kStateCount];
		DWORD m_scissorBefore;
	};

	// ---- textures

	void SetTexture(
		IDirect3DDevice9* device, unsigned int stage, const SlTexture* texture, bool isLinear, bool readsFour = false)
	{
		device->SetTexture(
			stage, texture != 0 ? texture->m_platform.m_pTexture : 0); // (none: the occlusion switched off)
		device->SetSamplerState(stage, D3DSAMP_MINFILTER, isLinear ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		device->SetSamplerState(stage, D3DSAMP_MAGFILTER, isLinear ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
		device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		device->SetSamplerState(stage, D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP);
		device->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, 0);
		device->SetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, readsFour ? kReadFour : kReadOne);
		if (!readsFour)
		{
			device->SetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, 0);
		}
	}

	// The shadow at half size in one of the engine's own stages, and what was in it back at the end.
	class HalfShadowInStage
	{
	public:
		HalfShadowInStage(IDirect3DDevice9* device, IDirect3DTexture9* half) : m_device(device)
		{
			device->GetTexture(kHalfStage, &m_textureBefore);
			for (unsigned int i = 0; i < kSamplerStates; ++i)
			{
				device->GetSamplerState(kHalfStage, kSampler[i].state, &m_before[i]);
				device->SetSamplerState(kHalfStage, kSampler[i].state, kSampler[i].value);
			}
			device->SetTexture(kHalfStage, half);
		}

		~HalfShadowInStage()
		{
			m_device->SetTexture(kHalfStage, m_textureBefore);
			if (m_textureBefore != 0)
			{
				m_textureBefore->Release();
			}
			for (unsigned int i = 0; i < kSamplerStates; ++i)
			{
				m_device->SetSamplerState(kHalfStage, kSampler[i].state, m_before[i]);
			}
		}

	private:
		static const unsigned int kSamplerStates = 8;

		static const struct SamplerState
		{
			D3DSAMPLERSTATETYPE state;
			DWORD value;
		} kSampler[kSamplerStates];

		IDirect3DDevice9* m_device;
		IDirect3DBaseTexture9* m_textureBefore = 0;
		DWORD m_before[kSamplerStates];
	};

	const HalfShadowInStage::SamplerState HalfShadowInStage::kSampler[] = {
		{D3DSAMP_MINFILTER, D3DTEXF_LINEAR},
		{D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},
		{D3DSAMP_MIPFILTER, D3DTEXF_NONE},
		{D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP},
		{D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
		{D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP},
		{D3DSAMP_SRGBTEXTURE, 0},
		{D3DSAMP_MIPMAPLODBIAS, 0},
	};

	// The target for the shadow at half size: kept, and made again for another size.
	struct HalfShadow
	{
		IDirect3DTexture9* texture;
		unsigned int width, height;
	} s_half;

	bool MakeHalfShadow(IDirect3DDevice9* device, unsigned int width, unsigned int height)
	{
		if (s_half.texture != 0 && s_half.width == width && s_half.height == height)
		{
			return true;
		}
		if (s_half.texture != 0)
		{
			s_half.texture->Release();
		}
		s_half = {0, width, height};
		return device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_G16R16F, D3DPOOL_DEFAULT,
				   &s_half.texture, 0) == D3D_OK;
	}

	// How far the filter of a shadow reaches at least, in texels: enough to blend two, as in the game's own smooth
	// shadow (SlShadowSmooth_Set in SlScenePSSMMaskTask.cpp).
	const float kLeastReach = 1.5f;

	// 1 / the faded band of a split that is not faded: any point inside it counts in full.
	const float kNeverFaded = 1e30f;

	// What one of the engine's own texture stages held, to give back after the light has used the stage.
	struct StageBefore
	{
		SlSamplerWords sampler;
		SlTexture* texture;
		unsigned int lockedStages;
	};

	// ---- why the passes are drawn apart after all; the numbers in the log

	enum Reason
	{
		kSwitchedOff = 1,
		kOtherSuns = 2, // more than one, or one without a shadow
		kNoSun = 3,
		kFilterTooWide = 4,
		kNoVertexProgram = 5,
		kSplitsTurned = 6, // the splits' shadow textures don't lie the same way around
		kNoHalfShadow = 7,
		kOtherShadow = 8,
		kTaskOff = 9, // + 1 the sun's, + 2 the volumes', + 4 the fog's
		kNoDampProgram = 17,
		kHungBefore = 18, // the graphics chip did, with the light drawn like this (h_BlendsTwo: 3)
		kNotWholePicture = 20,
		kNoProgram = 30,     // + the kind
		kVolumeMissing = 100 // + 1, 2 and 4 for those that are there
	};

	// Always false; in the log when the reason changes.
	bool Refuse(int reason)
	{
		static int s_last = 0;
		if (reason != s_last)
		{
			s_last = reason;
			char text[64];
			snprintf(text, sizeof(text), "one lighting pass: not possible (%d)\n", reason);
			OutputDebugStringA(text);
		}
		return false;
	}

	// Whether the graphics chip takes SRCCOLOR2, or may do so.
	bool CanBlendTwo()
	{
		const unsigned int answer = h_BlendsTwo();
		return answer == 1 || answer == 2;
	}

	Way NextWay()
	{
		static const char* const s_ways = getenv("SART_LIGHTWAYS");
		if (s_ways == 0 || s_ways[0] == 0)
		{
			return kUsual;
		}
		static unsigned int s_turn = 0;
		return static_cast<Way>(s_ways[++s_turn % strlen(s_ways)]);
	}

	// ---- drawing

	// A corner of the quad: its place (4 numbers) and what the program gets (4, 3 and 4).
	const unsigned int kCornerFloats = 15;
	const DWORD kCornerFormat =
		D3DFVF_XYZW | D3DFVF_TEX3 | D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE3(1) | D3DFVF_TEXCOORDSIZE4(2);
	typedef float Quad[4][kCornerFloats];

	void DrawQuad(IDirect3DDevice9* device, const Quad& quad)
	{
		device->SetFVF(kCornerFormat);
		device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
	}

	// One frame's light. Draw goes through the steps, in the order in which they stand below it.
	class LightPass
	{
	public:
		LightPass(SlRenderContext& context, SlSceneManager* scene, const Tasks& tasks)
			: m_context(context), m_device(context.m_pDevice), m_scene(scene), m_tasks(tasks),
			  m_occlusion(tasks.fog->m_ssaoTask.Get()), m_shadows(tasks.mask->m_shadowTask.Get()),
			  m_output(m_occlusion != 0 ? m_occlusion->m_output.Get() : 0), m_blendsTwo(CanBlendTwo()),
			  m_shadowOf(ShadowOf(m_shadows))
		{
		}

		bool Draw(Way way)
		{
			if (!AreTasksUsual() || !FindSun() || !FindVolumes())
			{
				return false;
			}
			SetCamera();
			if ((m_shadowOf != kNothingAtAll && !CompareSplits()) || !ChoosePitches() || !ChoosePrograms(way))
			{
				return false;
			}
			m_occlusion->Process(m_context, m_scene);

			SlDisplay::BeginScene(m_context, 0);
			SetConstants();
			if (m_hasHalfShadow)
			{
				DrawHalfShadow();
			}
			SetTarget();
			DrawOtherLights();
			DrawLightQuad();
			PutBack();
			SlDisplay::EndScene(m_context, 0);
			return true;
		}

	private:
		// ---- 1. can it be done?

		bool AreTasksUsual() const
		{
			if (TestMode() == '0' || !SlSceneShortcut::IsTaken(SlSceneShortcut::kLightInOnePass) ||
				SlRenderer_IsDeferredShading() == 0 || SlScenePSSMTask::s_quality == 0)
			{
				return Refuse(kSwitchedOff);
			}
			if (h_BlendsTwo() == 3)
			{
				return Refuse(kHungBefore);
			}
			if (m_shadows == 0 || !HasUsualSplits() || m_tasks.mask->m_mode == 1)
			{
				return Refuse(kOtherShadow);
			}
			const int tasksOff = (m_tasks.shading->m_enabled == 0) + 2 * (m_tasks.volumes->m_enabled == 0) +
								 4 * (m_tasks.fog->m_enabled == 0);
			if (tasksOff != 0)
			{
				return Refuse(kTaskOff + tasksOff);
			}
			const SlViewport& viewport = m_tasks.shading->m_viewport;
			if (SlSceneSSAOTask::s_bMultiViewportLowQualityEnabled != 0 || m_output == 0 ||
				viewport.m_width != m_output->m_width || viewport.m_height != m_output->m_height)
			{
				return Refuse(kNotWholePicture);
			}
			return true;
		}

		// What casts a shadow. With the shadows off only the world itself does, where a track has models for that.
		enum Casters
		{
			kEverything,
			kTheWorld,
			kNothingAtAll
		};

		static Casters ShadowOf(const SlScenePSSMTask* shadows)
		{
			if (!SlScenePSSMTask::s_isOff || shadows == 0)
			{
				return kEverything;
			}
			const bool hasWorld = shadows->m_cascadeCount == 1 && shadows->m_useWorldSphere[0] != 0 &&
								  shadows->m_worldSphere.m_sphere.W() > 0.0f;
			return hasWorld ? kTheWorld : kNothingAtAll;
		}

		// Three splits, or two of which the last holds the whole world and so needs no third to fade into: the lowest
		// shadow level.
		bool HasUsualSplits() const
		{
			if (m_shadowOf != kEverything)
			{
				return true;
			}
			const unsigned int count = m_shadows->m_cascadeCount;
			return count == kSplits || (count == kSplits - 1 && m_shadows->m_useWorldSphere[count - 1] != 0);
		}

		// (the same question as the engine asks before it draws a light)
		bool IsLitBy(const SlSceneLight* light) const
		{
			const unsigned int mask = m_tasks.shading->m_sceneCamera.Get()->m_gatherMask;
			return (m_tasks.shading->m_modelMask & light->m_passFlags) != 0 && mask != 0 &&
				   (light->m_layerMask & mask) != 0;
		}

		// There has to be one, with a shadow.
		bool FindSun()
		{
			for (unsigned int i = 0; i < m_scene->GetLightCount(); ++i)
			{
				SlSceneLight* const light = m_scene->m_lights[i].Get();
				if (IsLitBy(light))
				{
					if (m_sun != 0 || light->m_castShadows == 0)
					{
						return Refuse(kOtherSuns);
					}
					m_sun = light;
				}
			}
			return m_sun != 0 || Refuse(kNoSun);
		}

		// The ambient light: all three textures or none.
		bool FindVolumes()
		{
			if (m_tasks.volumes->m_giEnabled == 0)
			{
				return true;
			}
			const int there = (m_tasks.volumes->m_giTexture0.Get() != 0) +
							  2 * (m_tasks.volumes->m_giTexture1.Get() != 0) +
							  4 * (m_tasks.volumes->m_giTexture2.Get() != 0);
			m_hasVolumes = there == 7;
			return m_hasVolumes || Refuse(kVolumeMissing + there);
		}

		// ---- 2. the camera, and the shadow as it sees that

		void SetCamera()
		{
			SlSceneCamera* const view = m_tasks.mask->m_sceneCamera.Get();
			m_camera = view->m_pCamera.Get();
			SlModelLibrary::SetViewMatrix(m_context, view->m_viewMatrix);
			m_camera->Set(m_context);

			SlSimdMath::SlVector4 scales[4];
			m_tasks.mask->SetupShadowConstantsAndMatrices(m_context, m_tasks.mask->m_depth, m_toShadow, scales);
			m_shadowMap = m_shadows->m_shadowTexture.Get();
			m_splits = m_shadows->m_cascadeCount;
			for (unsigned int i = 0; i < kSplits; ++i)
			{
				const float wanted =
					i < m_splits ? scales[i][0] * static_cast<float>(m_shadowMap->m_width) * 1.25f : 0.0f;
				m_reach[i] = wanted < kLeastReach ? kLeastReach : wanted;
			}
		}

		// The splits' shadow textures lie the same way around, so one ray does for the three: the first one's
		// (m_toShade), and what the others are of it.
		bool CompareSplits()
		{
			for (unsigned int i = 0; i < kSplits; ++i)
			{
				float m[3][4];
				SlMatrix4_StoreTransposed3x4(
					m[0], m_toShadow[i < m_splits ? i : m_splits - 1]); // (a split that isn't there: as the last)
				if (i == 0)
				{
					memcpy(m_toShade, m, sizeof(m));
				}
				for (unsigned int j = 0; j < 3; ++j)
				{
					const float* const a = m_toShade[j];
					const float along =
						(m[j][0] * a[0] + m[j][1] * a[1] + m[j][2] * a[2]) / (a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
					const float off =
						fabsf(m[j][0] - along * a[0]) + fabsf(m[j][1] - along * a[1]) + fabsf(m[j][2] - along * a[2]);
					if (!(off <= 1e-3f * (fabsf(m[j][0]) + fabsf(m[j][1]) + fabsf(m[j][2]))))
					{
						return Refuse(kSplitsTurned);
					}
					m_splitScale[i][j] = along;
					m_splitMove[i][j] = m[j][3];
				}
			}
			return true;
		}

		// How far apart the filter's groups of four texels are. At two texels every texel within reach is looked at.
		bool ChoosePitches()
		{
			for (unsigned int i = 0; i < kSplits; ++i)
			{
				// Nine groups do for a pixel that looks for itself, unless the shadow is wide up close: that leaves a
				// faint pattern in the edge. All else has sixteen, closer together.
				const bool hasSixteen = ChosenFilter() != ShadowFilter::EachPixel || (i == 0 && IsWideUpClose());
				const float reach = m_reach[i] + 0.5f;
				const float pitch = hasSixteen ? ceilf(reach * 0.5f) : m_reach[i] > 2.5f ? ceilf(reach / 1.5f) : 2.0f;
				m_pitches[i] = pitch < 2.0f ? 2.0f : pitch;
				if (m_pitches[i] > 8.0f)
				{
					return Refuse(kFilterTooWide);
				}
			}
			return true;
		}

		bool IsWideUpClose() const { return m_reach[0] > 4.0f; }
		bool HasGroundFog() const { return (m_kind & kGroundFog) != 0; }

		// ---- 3. the way of drawing, and its programs

		unsigned int ChooseKind() const
		{
			const bool isBroad = ChosenFilter() != ShadowFilter::EachPixel || m_reach[0] > 2.5f || m_reach[1] > 2.0f ||
								 m_reach[2] > 2.0f;
			// (as the original: no fog near the ground while the fog itself is off, SlSceneSSAOFogTask::Process)
			const bool hasGroundFog = m_context.m_fogParams.Z() != 0.0f && m_context.m_groundFog.Z() > 1e-06f;
			unsigned int kind = (m_hasVolumes ? kVolumes : 0) | (hasGroundFog ? kGroundFog : 0) |
								(m_shadowOf == kNothingAtAll ? kUnshadowed
									: m_shadowOf == kTheWorld ? kWorldOnly
									: isBroad                 ? kBroad
															  : 0) |
								(s_hasShine ? 0 : kMatte);
			if (m_way == kNarrowShadow)
			{
				kind &= ~kBroad;
			}
			if (m_way == kNoVolumes || m_way == kNoShadowNorVolumes)
			{
				kind &= ~kVolumes;
			}
			return kind;
		}

		IDirect3DPixelShader9* MeasuringProgram() const
		{
			switch (m_way)
			{
			case kBothSplits:
			case kByItself:
				return BothSplitsProgram(m_device);
			case kFourTogether:
				return FourTogetherProgram(m_device);
			default:
				return 0;
			}
		}

		bool ChoosePrograms(Way asked)
		{
			m_way = asked != kAsSetting ? asked : NextWay();
			if (getenv("SART_LIGHTWAYS") != 0) // (SASRT_PASSTIMES keeps the times of the ways apart, by this)
			{
				m_device->SetSamplerState(kShadowStage, D3DSAMP_MIPMAPLODBIAS, MAKEFOURCC('T', 'A', 'G', m_way));
			}
			m_kind = ChooseKind();
			if (CornerProgram(m_device) == 0)
			{
				return Refuse(kNoVertexProgram);
			}
			if (LightProgram(m_device, m_kind) == 0)
			{
				return Refuse(kNoProgram + m_kind);
			}
			if (!m_blendsTwo && DampProgram(m_device, HasGroundFog()) == 0)
			{
				return Refuse(kNoDampProgram);
			}
			if (ChosenFilter() == ShadowFilter::HalfSize && m_way != kFourTogether && m_shadowOf == kEverything)
			{
				const bool isEven = (m_output->m_width & 1) == 0 && (m_output->m_height & 1) == 0;
				m_hasHalfShadow = isEven && HalfShadowProgram(m_device) != 0 &&
								  MakeHalfShadow(m_device, m_output->m_width / 2, m_output->m_height / 2);
				return m_hasHalfShadow || Refuse(kNoHalfShadow);
			}
			return true;
		}

		// ---- 4. the constants

		void SetConstants()
		{
			SetDepth();
			SetSun();
			for (unsigned int i = 0; i < 3; ++i)
			{
				// (without the occlusion the original has the fog alone)
				m_constants[kTint][i] = m_occlusion->m_enabled != 0 ? m_occlusion->m_settings.m_tintColour[i] : 1.0f;
			}
			SetFog();
			SlSimdMath::Inverse(SlSimdMath::SlMat(m_context.m_view)).Store(m_world);
			SetVolumes();
			SetShadow();
			SetHalfShadow();
		}

		void SetDepth()
		{
			const float cameraNear = m_camera->m_near;
			const float cameraFar = m_camera->m_far;
			m_constants[kDepthTint][0] = cameraFar / (cameraFar - cameraNear);
			m_constants[kDepthTint][1] = -cameraNear * cameraFar / (cameraFar - cameraNear);
		}

		// Its direction as the camera sees it.
		void SetSun()
		{
			SlSimdMath::SlVector4 direction;
			SlSimdMath::Normalise3(SlSimdMath::SlVec(m_sun->m_matrix.row[2])).Store(direction);
			float* const seen = m_constants[kSunDirection];
			float length = 0.0f;
			for (unsigned int i = 0; i < 3; ++i)
			{
				seen[i] = -(direction[0] * m_context.m_view.row[0][i] + direction[1] * m_context.m_view.row[1][i] +
							direction[2] * m_context.m_view.row[2][i]);
				length += seen[i] * seen[i];
			}
			length = sqrtf(length);
			for (unsigned int i = 0; i < 3; ++i)
			{
				seen[i] /= length;
				m_constants[kSunColour][i] = m_sun->m_light.Get()->m_colour[i];
			}
		}

		void SetFog()
		{
			const float fogLength = m_context.m_fogParams[1] - m_context.m_fogParams[0];
			m_constants[kFogRange][0] = m_context.m_fogParams[0];
			m_constants[kFogRange][1] = fogLength != 0.0f ? 1.0f / fogLength : 0.0f;
			m_constants[kFogRange][2] = m_context.m_fogParams[2];
			for (unsigned int i = 0; i < 3; ++i)
			{
				m_constants[kFogColour][i] = m_context.m_fogColour[i];
			}
			if (HasGroundFog())
			{
				const float height = m_context.m_groundFog[1] - m_context.m_groundFog[0];
				m_constants[kFogHeight][0] = m_context.m_groundFog[0];
				m_constants[kFogHeight][1] = height != 0.0f ? 1.0f / height : 1e30f;
				m_constants[kFogHeight][2] = m_context.m_groundFog[2];
			}
		}

		void SetVolumes()
		{
			const SlSceneDeferredGIShadingTask& volumes = *m_tasks.volumes;
			for (unsigned int i = 0; i < 3; ++i)
			{
				const float low = (&volumes.m_box.m_min.X())[i];
				const float scale = 1.0f / ((&volumes.m_box.m_max.X())[i] - low);
				for (unsigned int j = 0; j < 4; ++j)
				{
					m_constants[kToWorld + i][j] = m_world.row[j][i];
					m_toCell[i][j] = (m_world.row[j][i] - (j == 3 ? low : 0.0f)) * scale;
				}
				m_constants[kCellMove][i] = m_toCell[i][3];
			}
			m_constants[kCellMove][3] = m_world.row[3][1];
			for (unsigned int i = 0; i < 4; ++i)
			{
				m_constants[kDiffuseBlend][i] = volumes.m_vectorA[i];
				m_constants[kShineBlend][i] = volumes.m_vectorB[i] * (i == 3 ? 64.0f : 1.0f);
			}
		}

		void SetShadow()
		{
			const SlScenePSSMMaskTask& mask = *m_tasks.mask;
			for (unsigned int i = 0; i < kSplits; ++i)
			{
				float* const sphere = m_constants[kSpheres + i];
				memcpy(sphere, &m_shadows->m_viewSpheres[i], sizeof(float) * 4);
				if (i >= m_splits)
				{
					sphere[3] = 0.0f; // (no point is within a split that isn't there)
				}
				// (the last split is not faded out where it holds the whole world, as in
				// SlScenePSSMMaskTask::RenderSplits)
				const bool isWholeWorld = i == m_splits - 1 && m_shadows->m_useWorldSphere[i] != 0;
				m_constants[kFades][i] =
					isWholeWorld || i >= m_splits
						? kNeverFaded
						: 1.0f / (sphere[3] - SlSceneOnePass_UnblendedRadius(*m_shadows, i, mask.m_fade));
				m_constants[kWeights][i] = 1.0f / (m_reach[i] * m_reach[i]);
				m_constants[kPitches][i] = m_pitches[i];
				memcpy(m_constants[kSplitScale + i], m_splitScale[i], sizeof(m_splitScale[i]));
				memcpy(m_constants[kSplitMove + i], m_splitMove[i], sizeof(m_splitMove[i]));
				if (m_way == kNoShadow || m_way == kNoShadowNorVolumes)
				{
					sphere[3] = 0.0f; // (no point is within a split)
				}
			}
			m_constants[kPitches][3] = IsWideUpClose() ? 1.0f : 0.0f;

			const float extent = m_shadows->m_reach * 2.0f;
			m_constants[kBias][0] = mask.m_softNear / extent;
			m_constants[kBias][1] = mask.m_softFar / extent;
			m_constants[kBias][2] = mask.m_softness;
			m_constants[kBias][3] = mask.m_softness == 1.0f ? 1.0f : 0.0f;
			if (m_shadowOf == kTheWorld)
			{
				m_constants[kBias][1] = SlScenePSSMTask::kWorldBias / (2.0f * m_shadows->m_worldSphere.m_sphere.W());
			}

			// (as steep as in SlScenePSSMMaskTask's program)
			for (unsigned int i = 0; i < 2; ++i)
			{
				m_constants[kSteepest][i] = 6.0f * RowLength(2) / RowLength(i);
			}

			float* const size = m_constants[kShadowSize];
			size[0] = static_cast<float>(m_shadowMap->m_width);
			size[1] = static_cast<float>(m_shadowMap->m_height);
			size[2] = 1.0f / size[0];
			size[3] = 1.0f / size[1];
		}

		float RowLength(unsigned int row) const
		{
			const float* const m = m_toShade[row];
			return sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
		}

		void SetHalfShadow()
		{
			float* const move = m_constants[kHalfMove];
			move[0] = 0.5f / static_cast<float>(m_output->m_width);
			move[1] = 0.5f / static_cast<float>(m_output->m_height);
			move[2] = 0.003f;
			move[3] = 0.24f;
			static const char* const s_limits = getenv("SART_HALFLIMITS");
			if (s_limits != 0)
			{
				sscanf(s_limits, "%f,%f", &move[2], &move[3]);
			}
			if (m_way == kByItself)
			{
				move[2] = -1.0f;
			}
		}

		// ---- 5. the shadow at half size, in a pass of its own

		// The corners, moved by half a pixel (Direct3D 9's pixel centres), the ray with them; at half size (the lower
		// right one of each four pixels) the ray lies the other way from the pixel.
		void MakeCorners(Quad& quad, bool isHalf) const
		{
			const float tanX = tanf(m_camera->GetFovY() * 0.5f);
			const float tanY = tanf(m_camera->m_fovY * 0.5f);
			const float size = isHalf ? 2.0f : 1.0f;
			const float halfX = size / static_cast<float>(m_output->m_width);
			const float halfY = size / static_cast<float>(m_output->m_height);
			const float moveX = isHalf ? m_constants[kHalfMove][0] : 0.0f;
			const float moveY = isHalf ? m_constants[kHalfMove][1] : 0.0f;
			for (unsigned int i = 0; i < 4; ++i)
			{
				const float u = (i & 1) != 0 ? 1.0f : 0.0f;
				const float v = (i & 2) != 0 ? 1.0f : 0.0f;
				const float x = u * 2.0f - 1.0f - halfX;
				const float y = 1.0f - v * 2.0f + halfY;
				const float rayX = (isHalf ? u * 2.0f - 1.0f : x) * tanX;
				const float rayY = (isHalf ? 1.0f - v * 2.0f : y) * tanY;
				float corner[kCornerFloats] = {x, y, 1.0f, 1.0f, u + moveX, v + moveY, rayX, rayY};
				for (unsigned int j = 0; j < 3; ++j)
				{
					corner[8 + j] = m_toShade[j][0] * rayX + m_toShade[j][1] * rayY - m_toShade[j][2];
					corner[11 + j] = m_toCell[j][0] * rayX + m_toCell[j][1] * rayY - m_toCell[j][2];
				}
				corner[14] = m_world.row[0][1] * rayX + m_world.row[1][1] * rayY - m_world.row[2][1];
				memcpy(quad[i], corner, sizeof(corner));
			}
		}

		void DrawHalfShadow()
		{
			IDirect3DSurface9* surface = 0;
			s_half.texture->GetSurfaceLevel(0, &surface);
			for (unsigned int i = 1; i < 4; ++i)
			{
				m_device->SetRenderTarget(i, 0);
			}
			m_device->SetDepthStencilSurface(0);
			m_device->SetRenderTarget(0, surface);
			surface->Release();
			D3DVIEWPORT9 before;
			m_device->GetViewport(&before);
			const D3DVIEWPORT9 all = {0, 0, s_half.width, s_half.height, 0.0f, 1.0f};
			m_device->SetViewport(&all);
			{
				const HalfShadowState state(m_device);
				m_device->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0);
				SetTexture(m_device, kDepthStage, m_tasks.mask->m_depth.Get(), false);
				SetTexture(m_device, kShadowStage, m_shadowMap, false, true);
				m_device->SetVertexShader(CornerProgram(m_device));
				m_device->SetPixelShader(HalfShadowProgram(m_device));
				m_device->SetPixelShaderConstantF(0, m_constants[0], kConstantCount);
				Quad quad;
				MakeCorners(quad, true);
				DrawQuad(m_device, quad);
			}
			m_device->SetViewport(&before);
			m_device->SetVertexShader(m_context.m_pVertexShader);
			m_context.m_pixelConstantsSet = 0;
		}

		// ---- 6. the target, and the lights that the engine draws itself

		void SetTarget()
		{
			SlRenderTarget target = m_tasks.shading->m_renderTarget;
			target.m_colour[0].m_texture = m_occlusion->m_output;
			SlRenderer::SetRenderTarget(m_context, target, 0, 0);
			SlRenderer::PushViewport(m_context, m_tasks.shading->m_viewport);
			SlRenderStateManager::PushState(m_context, m_tasks.shading->m_renderState, 1);
			// (the depth read from the start, so the driver keeps it for reading only through all of this: a change
			// splits the pass)
			m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			m_device->SetTexture(kDepthStage, m_tasks.mask->m_depth->m_platform.m_pTexture);
			m_device->SetPixelShader(LightProgram(m_device, m_kind));
			const D3DCOLOR purple = 0xFFFF00FF;
			m_device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_STENCIL, TestMode() == '3' ? purple : 0, 1.0f, 0);
		}

		// The point and spot lights; it also leaves in the shared constants what the original does.
		void DrawOtherLights()
		{
			SlModelLibrary::SetWorldMatrix(m_context, g_SlMatrix4_Identity);
			SlSimdMath::SlVector4 ambient = g_SlVector4_Zero;
			for (unsigned int i = 0; i < m_scene->GetType1LightCount(); ++i)
			{
				const SlSceneRef<SlSceneLight> light = m_scene->m_type1Lights[i];
				if (IsLitBy(light.Get()))
				{
					(SlSimdMath::SlVec(light->m_light.Get()->m_colour) + SlSimdMath::SlVec(ambient)).Store(ambient);
				}
			}
			for (unsigned int i = 0; i < 3; ++i)
			{
				m_constants[kAmbient][i] = ambient[i];
			}
			SlModelLibrary::SetAmbient(m_context, ambient);
			SlModelLibrary::SetLight(m_context, m_sun->m_matrix, 0, m_sun->m_light.Get());
			m_tasks.shading->RenderLights(m_context, m_scene);
		}

		// ---- 7. all other light over that

		void DrawLightQuad()
		{
			for (const auto& wanted : kStates)
			{
				if (m_context.m_renderStates[wanted.state] != wanted.forLight)
				{
					m_device->SetRenderState(wanted.state, wanted.forLight);
				}
			}
			SetTextures();
			m_device->SetVertexShader(CornerProgram(m_device));
			m_device->SetPixelShaderConstantF(0, m_constants[0], kConstantCount);
			if (m_way == kNothing)
			{
				return;
			}
			Quad quad;
			MakeCorners(quad, false);
			if (!m_blendsTwo)
			{
				ScaleApart(quad);
			}
			IDirect3DPixelShader9* const forMeasuring = MeasuringProgram();
			m_device->SetPixelShader(forMeasuring != 0 ? forMeasuring : LightProgram(m_device, m_kind));
			if (m_hasHalfShadow)
			{
				const HalfShadowInStage half(m_device, s_half.texture);
				DrawQuad(m_device, quad);
			}
			else
			{
				DrawQuad(m_device, quad);
			}
		}

		// For a graphics chip that refuses SRCCOLOR2: what the other lights drew is scaled first, by a quad of its own,
		// and the light added to that.
		void ScaleApart(const Quad& quad)
		{
			m_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
			m_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
			m_device->SetPixelShader(DampProgram(m_device, HasGroundFog()));
			DrawQuad(m_device, quad);
			m_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			m_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		}

		void SetTextures()
		{
			SetTexture(m_device, kDepthStage, m_tasks.mask->m_depth.Get(), false);
			SetTexture(m_device, kShadowStage, m_shadowMap, false, true);
			SetTexture(m_device, kGlowStage, m_occlusion->m_extra.Get(), false);
			// (4 and 5: the colours and the normals among the textures of the material that the volumes are drawn with)
			SetTexture(m_device, kColourStage, m_tasks.volumes->m_material->GetTexture(m_context, 4).Get(), false);
			SetTexture(m_device, kNormalStage, m_tasks.volumes->m_material->GetTexture(m_context, 5).Get(), false);
			SetTexture(m_device, kOcclusionStage, m_occlusion->m_result.Get(), true);
			if (m_hasVolumes)
			{
				SetTexture(m_device, kVolume0Stage, m_tasks.volumes->m_giTexture0.Get(), true);
				SetTexture(m_device, kVolume1Stage, m_tasks.volumes->m_giTexture1.Get(), true);
				// The last of the engine's own stages: through the engine, so it knows. The shadow task left the shadow
				// map there, for what is drawn later and reads it by itself: the water and the other transparent things
				// (SlScenePSSMTask::Process). PutBack gives it back; without that they get no sun.
				m_stageBefore = {m_context.m_samplerBits[kVolume2Stage], m_context.m_stageTextures[kVolume2Stage],
					m_context.m_lockedStages};
				m_hasBorrowedStage = true;
				SlSamplerState linear;
				linear.SetAddressU(SlTextureAddress_Clamp);
				linear.SetAddressV(SlTextureAddress_Clamp);
				linear.SetAddressW(SlTextureAddress_Clamp);
				linear.SetMinFilter(SlTextureFilter_Linear);
				linear.SetMagFilter(SlTextureFilter_Linear);
				linear.SetMipFilter(SlTextureFilter_Linear);
				SlRenderer_SetSamplerTexture(m_context, kVolume2Stage, &linear, &m_tasks.volumes->m_giTexture2);
			}
		}

		// ---- 8. everything back as the engine thinks that it is

		void PutBack()
		{
			for (unsigned int i = kDepthStage; i < kStageCount; ++i)
			{
				m_device->SetTexture(i, 0);
			}
			m_device->SetSamplerState(kShadowStage, D3DSAMP_MIPMAPLODBIAS, kReadOne);
			m_device->SetSamplerState(kShadowStage, D3DSAMP_MIPMAPLODBIAS, 0);
			if (m_hasBorrowedStage)
			{
				SlRenderContext_ApplySampler(
					m_context, kVolume2Stage, &m_stageBefore.sampler, SlResPtr<SlTexture>(m_stageBefore.texture));
				m_context.m_lockedStages = m_stageBefore.lockedStages;
			}
			m_device->SetVertexShader(m_context.m_pVertexShader);
			m_device->SetPixelShader(m_context.m_pPixelShader);
			for (const auto& changed : kStates)
			{
				if (m_context.m_renderStates[changed.state] != changed.forLight)
				{
					m_device->SetRenderState(changed.state, m_context.m_renderStates[changed.state]);
				}
			}
			m_context.m_pixelConstantsSet = 0; // (the shared constants the engine takes for set)
			SlRenderStateManager::PopState(m_context, 1);
			SlRenderer::PopViewport(m_context);
		}

		SlRenderContext& m_context;
		IDirect3DDevice9* const m_device;
		SlSceneManager* const m_scene;
		const Tasks& m_tasks;
		SlSceneSSAOTask* const m_occlusion;
		const SlScenePSSMTask* const m_shadows;
		const SlTexture* const m_output; // the picture that the light goes to
		const bool m_blendsTwo;
		const Casters m_shadowOf;
		const SlTexture* m_shadowMap = 0;
		SlSceneLight* m_sun = 0;
		SlCamera* m_camera = 0;
		bool m_hasVolumes = false;
		bool m_hasHalfShadow = false;
		bool m_hasBorrowedStage = false;
		StageBefore m_stageBefore = {};
		Way m_way = kUsual;
		unsigned int m_kind = 0;

		SlSimdMath::SlMatrix4 m_toShadow[4];
		float m_toShade[kSplits][4]; // from a point as the camera sees it to its place in the first split's shadow
		float m_splitScale[kSplits][3], m_splitMove[kSplits][3]; // from there to the other splits'
		unsigned int m_splits = kSplits;                         // how many of them the shadow has: three, or two
		float m_reach[kSplits];                                  // how far the filter of each split reaches, in texels
		float m_pitches[kSplits];                                // and how far apart its groups of four are
		SlSimdMath::SlMatrix4 m_world;                           // from a point as the camera sees it to the world
		float m_toCell[3][4];                                    // ... and to its place in the light volumes
		float m_constants[kConstantCount][4] = {};
	};
} // namespace

namespace OnePass
{
	char TestMode()
	{
		static const char* const s_env = getenv("SART_ONEPASS");
		return s_env != 0 ? s_env[0] : 0;
	}

	bool DrawLight(SlRenderContext& context, SlSceneManager* scene, const Tasks& tasks, Way way)
	{
		if (!LightPass(context, scene, tasks).Draw(way))
		{
			return false;
		}
		static int s_times = 0;
		if (++s_times == 1 || s_times == 1000)
		{
			OutputDebugStringA("one lighting pass: drawn\n");
		}
		return true;
	}
} // namespace OnePass

void SlSceneOnePass_SetShine(bool hasShine)
{
	s_hasShine = hasShine;
}
