// The movie player's render-thread half: the tasks the game thread queues (initialise, play, stop,
// shut down, update), the CRI heap and player, and a scene task that draws the frame textures with the
// movie material.

#include "ExternalLibraries/cri/dev_libs/CriBase2/src/CriError/CriError.h"
#include "SlCore/Common/FnvHashLiteral.h"
#include "ExternalLibraries/cri/dev_libs/CriBase2/src/CriHeap/CriHeap.h"
#include "ExternalLibraries/cri/dev_libs/CriMovie/src/CriMvEasy/crimv_common.h"
#include "ExternalLibraries/cri/dev_libs/CriMovie/src/CriMvEasy/crimveasy_player.h"
#include "ExternalLibraries/cri/samples/crimovie/simple_playback/CriSmpMvFileReaderWin32fsLoc.h"
#include "ExternalLibraries/cri/samples/crimovie/simple_playback/CriSmpMvSoundPc.h"
#include "ExternalLibraries/cri/samples/crimovie/simple_playback/CriSmpMvSystemTimerLoc.h"
#include "MoviePlayer2.h"
#include "SeRender/Common/SeWindow.h"
#include "SeCore/Common/SeTickRate.h"
#include "SlRender/Common/SlMaterial2.h"
#include "SlRender/Common/SlRenderer.h"
#include "SlRender/Common/SlSampler.h"
#include "SlSceneManager/Common/SlScenePostObject.h"
#include "SlSceneManager/Common/SlScenePostTask.h"
#include "SlSceneManager/Common/SlSceneTonalBloomColourGradingTask.h"
#include "SlRender/Common/SlTexture.h"
#include "SlRender/PcDx9/SlTexture_Platform.h"
#include "Libraries/Race/Source/RacingGame/cFrontEndManager.h"
#include "SlMemory/Common/SlMemory.h"
#include "SlRender/PcDx9/SlRenderContext.h"
#include "SlSceneManager/Common/SlResPtr.h"
#include "SlResourceDatabase/Common/SlResourceDatabase.h"
#include "SlSceneManager/Common/SlSceneRef.h"
#include "SlRender/Common/SlTextureLock.h"
#include "MoviePlayer2Request.h"
#include "SlSceneManager/Common/SlSceneAllocator.h"
#include "ExternalLibraries/cri/dev_libs/sofdec/src/sfdcore/mpv/CriApi.h"
#include "MoviePlayer2Shaders.h"
#include "SlRender/PcDx9/SlDisplay_Platform.h"
#include "SlRender/PcDx9/SlRenderer_Platform.h"
#include "SlRender/Common/SlDisplay.h"
#include "SlRender/Common/SlRenderStateManager.h"
#include "SlAudio_Wwise/Common/SlAudio_Wwise.h"
#include <new>
#include <stdio.h>
#include <string.h>

// the movie's two frame textures, filled in turn by the render thread's update and released by its
// shutdown. Guessed: the name.
SlResPtr<SlTexture> g_MoviePlayer2_FrameTextures[2];
SlResPtr<SlMaterial2> g_MoviePlayer2_Material;  // 0x00EC202C the instance drawing them

CriMvEasyPlayer* g_MoviePlayer2_Player;  // 0x00E9A9A4 (the CRI movie player while one exists)
SlSceneRef<SlScenePostTask> g_MoviePlayer2_PostTask;  // 0x00EC2028 the scene task

unsigned char* g_MoviePlayer2_HeapMemory;  // 0x00E9A994
CriSmpMvFileReaderWin32fsLoc* g_MoviePlayer2_Reader;  // 0x00E9A998
CriSmpMvSystemTimerLoc* g_MoviePlayer2_Timer;  // 0x00E9A99C
CriSmpMvSoundPc* g_MoviePlayer2_Sound;  // 0x00E9A9A0
unsigned int g_MoviePlayer2_FrameIndex;  // 0x00E9A9A8 the frame texture written next
SlSceneRef<SlScenePostObject> g_MoviePlayer2_PostObject;  // 0x00EC2038 its one post object

// set by the first CRI error (the render-side shutdown and update then leave the player alone)
bool g_MoviePlayer2_CriFailed;  // 0x00E9A95E

#ifdef SASRT_MOBILE
// The PC's movie decoder is x86 code; the port has one of its own (the host's movie.h), started, asked for the picture that is
// due and stopped here. A movie whose file is not there is a second of black: the callers wait for a movie to run before
// they wait for it to end.
extern "C" int h_MovieOpen(const char* name, int loop, int heard);
extern "C" void h_MovieStop();
extern "C" int h_MovieState(int* width, int* height);
extern "C" int h_MovieDue();
extern "C" int h_MoviePicture(unsigned char* to, int pitch);
#endif

// Not in the original: the movie's clock at the last update (MoviePlayer2_FollowSound)
unsigned __int64 g_MoviePlayer2_LastClock;

// the stop task: the render thread stops the movie player, if there is one
void MoviePlayer2::StopMovie(SlRenderContext&, void*)
{
#ifdef SASRT_MOBILE
	h_MovieStop();
	return;
#endif
	if (g_MoviePlayer2_Player)
	{
		g_MoviePlayer2_Player->Stop(CriMv::ErrorContainer);
	}
}

// the CRI error callback the render-side initialise registers
void MoviePlayer2_OnCriError(const char*, size_t, size_t, void*)
{
	if (!g_MoviePlayer2_CriFailed)
	{
		g_MoviePlayer2_CriFailed = true;
	}
}

#ifdef SASRT_MOBILE
static LARGE_INTEGER s_blankMovieEnd;
static bool s_movieHeard;

static void MoviePlayer2_StartHostMovie(const PlayMovieRequest* request)
{
	if (h_MovieOpen(request->m_name, request->m_loop, s_movieHeard && !SlAudio_Wwise::ms_DisableAudio) != 0)
	{
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&s_blankMovieEnd);
	s_blankMovieEnd.QuadPart += frequency.QuadPart;
	MoviePlayer2::ms_bRunning = true;
	MoviePlayer2::ms_bStopped = false;
}

static void MoviePlayer2_UpdateHostMovie(SlRenderContext& context)
{
	int width = 0;
	int height = 0;
	const int state = h_MovieState(&width, &height);
	if (state == 0)
	{
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		if (MoviePlayer2::ms_bRunning && now.QuadPart >= s_blankMovieEnd.QuadPart)
		{
			MoviePlayer2::ms_bRunning = false;
			MoviePlayer2::ms_bStopped = true;
		}
		return;
	}
	if (state == 3)
	{
		h_MovieStop();
		if (g_MoviePlayer2_PostTask.Get() != 0)
		{
			g_MoviePlayer2_PostTask->m_enabled = 0;
		}
		s_blankMovieEnd.QuadPart = 0;
		MoviePlayer2::ms_bStopped = true;
		MoviePlayer2::ms_bRunning = false;
		return;
	}
	if (state != 2 || context.m_deviceLost != 0)
	{
		return;
	}
	MoviePlayer2::ms_bRunning = true;
	if (g_MoviePlayer2_FrameTextures[0] == SlResPtr<SlTexture>())
	{
		SlTextureCreationParams params;
		params.m_format = 1;
		params.m_compressed = 0;
		params.m_width = width;
		params.m_height = height;
		params.m_depth = 1;
		params.m_arraySize = 1;
		params.m_cubeMap = 0;
		params.m_renderTarget = 0;
		g_MoviePlayer2_FrameTextures[0] = SlTexture_Create();
		g_MoviePlayer2_FrameTextures[0]->Create(context, params);
		g_MoviePlayer2_FrameTextures[1] = SlTexture_Create();
		g_MoviePlayer2_FrameTextures[1]->Create(context, params);
	}
	if (h_MovieDue() == 0 || g_MoviePlayer2_Material.Get() == 0)
	{
		return;
	}
	SlTextureLock lock;
	const SlResPtr<SlTexture>& texture = g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex];
	texture->m_platform.Lock(context, &lock, 0, 0, 2);
	if (lock.m_pBits != 0)
	{
		h_MoviePicture(reinterpret_cast<unsigned char*>(lock.m_pBits), lock.m_pitch);
	}
	texture->m_platform.Unlock(context, &lock, 0, 0);
	if (g_MoviePlayer2_Material->m_samplers[0] != 0)
	{
		g_MoviePlayer2_Material->m_samplers[0]->SetTexture(context, texture);
	}
	g_MoviePlayer2_FrameIndex ^= 1;
	g_MoviePlayer2_PostTask->m_enabled = 1;
}
#endif

// the play request's file opened and started
void MoviePlayer2::PlayMovie(SlRenderContext& context, void* data)
{
#ifdef SASRT_MOBILE
	MoviePlayer2_StartHostMovie(static_cast<const PlayMovieRequest*>(data));
	return;
#endif
	const PlayMovieRequest* const request = static_cast<const PlayMovieRequest*>(data);
	const int loop = request->m_loop;
	char path[256];
	sprintf(path, "Data\\Movies\\%s.usm", request->m_name);
	if (g_MoviePlayer2_Player != 0)
	{
		CriError error;
		g_MoviePlayer2_Player->SetFile(path, error);
		g_MoviePlayer2_Player->Prepare(error);
		g_MoviePlayer2_Player->Start(error);
		g_MoviePlayer2_Player->SetLoop(loop, CriMv::ErrorContainer);
	}
}

// the movie material on the post object, in pass 0
void MoviePlayer2_SetPostMaterial(SlScenePostObject* object)
{
	object->m_material = g_MoviePlayer2_Material;
	object->m_pass = 0;
	object->m_passArg = 0;
}

// Not in the original: the movie's task, which first clears the whole target to black: beside the picture on a screen that
// is not 16:9 the scene behind it could be seen.
class MoviePostTask : public SlScenePostTask
{
public:
	virtual void Process(SlRenderContext& context, SlSceneManager* scene)
	{
		const SlTexture* const target = m_renderTarget.m_colour[0].m_texture.Get();
		if (target != 0 && (m_viewport.m_width < target->m_width || m_viewport.m_height < target->m_height))
		{
			const unsigned short width = static_cast<unsigned short>(target->m_width);
			const unsigned short height = static_cast<unsigned short>(target->m_height);
			SlRenderTargetClear black;
			black.m_flags = kClear_ColourMask;
			SlDisplay::BeginScene(context, 0);
			SlRenderer::SetRenderTarget(context, m_renderTarget, 0, 0);
			SlRenderer::PushViewport(context, SlViewport(0, 0, width, height, 0.0f, 1.0f, 0, 0, width, height));
			SlRenderStateManager::PushState(context, m_renderState, 1);
			SlRenderer_Platform::ClearRenderTarget(context, black);
			SlRenderStateManager::PopState(context, 1);
			SlRenderer::PopViewport(context);
			SlDisplay::EndScene(context, 0);
		}
		SlScenePostTask::Process(context, scene);
	}
};

// the CRI heap (10 MB of the game's memory), the player with its reader and timer (sound only when
// asked for) and the scene task, in the main render node; its picture in a 16:9 band
void MoviePlayer2::Initialise(SlRenderContext& context, void* data)
{
	const bool sound = data != 0;
#ifndef SASRT_MOBILE
	criErr_SetCallback(&MoviePlayer2_OnCriError);
	g_MoviePlayer2_HeapMemory = new(4) unsigned char[0xA00000];
	criheap_initialize();
	g_criSmpMv_Heap = criHeap_Create(g_MoviePlayer2_HeapMemory, 0xA00000);
	CriMv::Initialize(CriMv::ErrorContainer);
	criSmpMvSound_InitializeDevice();
	criSmpMvSoundPc_Initialize();
	criHeap_InitializeUsers(&g_criHeap_UsersError);
	g_MoviePlayer2_Reader = criSmpMvFileReaderWin32fsLoc_Create(g_criSmpMv_Heap);
	_criheap_struct* const heap = g_criSmpMv_Heap;
	CriSmpMvSystemTimerLoc* const timer = new (heap, "CriSmpMvSystemTimerLoc", 4) CriSmpMvSystemTimerLoc;
	timer->m_heap = heap;
	timer->m_pTimer = 0;
	timer->m_pausedTime = 0;
	g_MoviePlayer2_LastClock = 0;
	g_MoviePlayer2_Timer = timer;
	if (sound)
	{
		g_MoviePlayer2_Sound = criSmpMvSoundPc_Create();
	}
	g_MoviePlayer2_Player = crimveasy_Create(g_criSmpMv_Heap, g_MoviePlayer2_Reader, g_MoviePlayer2_Timer, g_MoviePlayer2_Sound, CriMv::ErrorContainer);
#else
	s_movieHeard = sound;
#endif
	SlResPtr<SlMaterial2> material = SlResourceDatabase::FindResourceByHash<SlMaterial2>(SlStringIdHash<15>::Calc("movie.material",
		kFnvOffsetBasis), SlStringIdHash<12>::Calc("SlMaterial2", kFnvOffsetBasis) >> 4, 1);
	if (material.Get() == 0)
	{
		SlResourceDatabase_RegisterData(g_MoviePlayer2_MaterialData, g_MoviePlayer2_MaterialDataSize, g_MoviePlayer2_MaterialData2, g_MoviePlayer2_MaterialData2Size, &context, 0);
		material = SlResourceDatabase::FindResourceByHash<SlMaterial2>(SlStringIdHash<15>::Calc("movie.material", kFnvOffsetBasis),
			SlStringIdHash<12>::Calc("SlMaterial2", kFnvOffsetBasis) >> 4, 1);
	}
	g_MoviePlayer2_Material = SlMaterial2_Allocate();
	g_MoviePlayer2_Material->Instance(context, material);
	MoviePlayer2::ms_bRunning = false;
	MoviePlayer2::ms_bStopped = false;
	g_MoviePlayer2_PostObject = SlScenePostObject_Create();
	MoviePlayer2_SetPostMaterial(g_MoviePlayer2_PostObject.Get());
	g_MoviePlayer2_PostTask = SlSceneRef<SlScenePostTask>(new (g_SlSceneAllocator.m_pAllocLow(sizeof(MoviePostTask), 16)) MoviePostTask());
	g_MoviePlayer2_PostTask->m_enabled = 0;
	SlScenePostTask* const task = g_MoviePlayer2_PostTask.Get();
	task->m_numObjects = 1;
	unsigned int count = task->m_numObjects;
	SlSceneRef<SlScenePostObject>* const objects = static_cast<SlSceneRef<SlScenePostObject>*>(g_SlSceneAllocator.m_pAllocLow(count * sizeof(SlSceneRef<SlScenePostObject>), 16));
	if (objects != 0)
	{
		SlSceneRef<SlScenePostObject>* object = objects;
		for (; count != 0; --count, ++object)
		{
			new (object) SlSceneRef<SlScenePostObject>();
		}
	}
	task->m_pObjects = objects;
	g_MoviePlayer2_PostTask->SetObject(0, g_MoviePlayer2_PostObject);
	g_MoviePlayer2_PostTask->m_renderTarget.m_colour[0].m_texture = g_SlDefaultColourTarget;
	const SlTexture* const target = g_SlDefaultColourTarget.Get();
	MoviePlayer2_FitBand(g_MoviePlayer2_PostTask->m_viewport, target->m_width, target->m_height);
	g_MoviePlayer2_PostTask->m_clear.m_flags = 0;
	SlScenePostTask* const states = g_MoviePlayer2_PostTask.Get();
	states->m_renderState.m_bits.m_depthEnable = 0;
	states->m_renderState.m_bits2.m_depthEnable = 0;
	states->m_renderState.m_bits.m_depthWriteEnable = 0;
	states->m_renderState.m_bits2.m_depthWriteEnable = 0;
	states->m_renderState.m_masks[0] |= SlRenderStateMask0_DepthEnable | SlRenderStateMask0_DepthWriteEnable;
	MoviePlayer2::AddSceneTask(context, g_MoviePlayer2_PostTask);
	g_MoviePlayer2_RenderReady = true;
}

// everything undone in reverse; unless CRI failed the player runs until it has stopped
void MoviePlayer2::Shutdown(SlRenderContext& context, void*)
{
	if (!g_MoviePlayer2_RenderReady)
	{
		return;
	}
	if (g_MoviePlayer2_PostTask.Get() != 0)
	{
		g_MoviePlayer2_PostTask->SetObject(0, SlSceneRef<SlScenePostObject>());
		MoviePlayer2::RemoveSceneTask(context, g_MoviePlayer2_PostTask);
		g_MoviePlayer2_PostTask = SlSceneRef<SlScenePostTask>();
	}
	g_MoviePlayer2_PostObject = SlSceneRef<SlScenePostObject>();
#ifdef SASRT_MOBILE
	h_MovieStop();
#endif
	if (g_MoviePlayer2_Player != 0)
	{
		g_MoviePlayer2_Player->Stop(CriMv::ErrorContainer);
		if (!g_MoviePlayer2_CriFailed)
		{
			int status = g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer);
			while (status != 6 && status != 0 && status != 7)
			{
				g_MoviePlayer2_Player->SyncMasterTimer(CriMv::ErrorContainer);
				g_MoviePlayer2_Player->executeUpdate(CriMv::ErrorContainer);
				g_MoviePlayer2_Player->Update(CriMv::ErrorContainer);
				status = g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer);
			}
		}
		g_MoviePlayer2_Player->Destroy(CriMv::ErrorContainer);
		g_MoviePlayer2_Player = 0;
	}
	if (g_MoviePlayer2_Sound != 0)
	{
		g_MoviePlayer2_Sound->Destroy();
		g_MoviePlayer2_Sound = 0;
	}
	if (g_MoviePlayer2_Timer != 0)
	{
		g_MoviePlayer2_Timer->Destroy();
		g_MoviePlayer2_Timer = 0;
	}
	if (g_MoviePlayer2_Reader != 0)
	{
		g_MoviePlayer2_Reader->Destroy();
		g_MoviePlayer2_Reader = 0;
	}
	g_MoviePlayer2_FrameTextures[0] = SlResPtr<SlTexture>();
	g_MoviePlayer2_FrameTextures[1] = SlResPtr<SlTexture>();
	g_MoviePlayer2_Material = SlResPtr<SlMaterial2>();
#ifndef SASRT_MOBILE
	criSmpMvSound_FinalizeDevice();
	CriMv::Finalize(CriMv::ErrorContainer);
	if (g_criSmpMv_Heap != 0)
	{
		criHeap_Destroy(g_criSmpMv_Heap);
		g_criSmpMv_Heap = 0;
	}
	criheap_finalize();
#endif
	if (g_MoviePlayer2_HeapMemory != 0)
	{
		delete[] g_MoviePlayer2_HeapMemory;
		g_MoviePlayer2_HeapMemory = 0;
	}
	MoviePlayer2::ms_bRunning = false;
	MoviePlayer2::ms_bStopped = false;
	g_MoviePlayer2_RenderReady = false;
}

// Not in the original: the movie's speed for the self-test log ("# movie"): the time from the frame shown before in the
// movie and in real time, summed (a frame not after the one before starts a movie)
void MoviePlayer2_CountFrame(const CriMvPlayerFrameInfo& frame)
{
	static double s_movieMs = 0.0;
	static double s_realMs = 0.0;
	static double s_movieSum = 0.0;
	static double s_realSum = 0.0;
	if (frame.m_timeUnit == 0)
	{
		return;
	}
	LARGE_INTEGER now;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	const double realMs = static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart);
	const double movieMs = static_cast<double>(frame.m_time) * 1000.0 / static_cast<double>(frame.m_timeUnit);
	if (SeTickRate::g_statMovieFrames != 0 && s_movieMs < movieMs)
	{
		s_movieSum += movieMs - s_movieMs;
		s_realSum += realMs - s_realMs;
	}
	s_movieMs = movieMs;
	s_realMs = realMs;
	SeTickRate::g_statMovieMs = static_cast<unsigned int>(s_movieSum);
	SeTickRate::g_statMovieRealMs = static_cast<unsigned int>(s_realSum);
	++SeTickRate::g_statMovieFrames;
}

// Not in the original: after a stall of the updates (the device reset when the player comes back to the full screen game
// takes over a second) the movie's clock goes back to where its sound is. The sound plays on only for as long as it has
// data, and only the updates give it more. The clock is real time, so it would stay ahead by the rest of the stall, and
// so would the picture; the two come from one stream, so the picture then waited for the sound's data to be used up and
// came in bursts for the rest of the movie.
void MoviePlayer2_FollowSound()
{
	const unsigned __int64 kStallMs = 100;
	if (g_MoviePlayer2_Timer == 0)
	{
		return;
	}
	unsigned __int64 clock;
	unsigned __int64 unit;
	g_MoviePlayer2_Timer->GetTime(&clock, &unit);
	const unsigned __int64 last = g_MoviePlayer2_LastClock;
	g_MoviePlayer2_LastClock = clock;
	// (a clock before the last one is a new movie's; once the sound has ended the picture has the stream to itself)
	if (clock < last + kStallMs || g_MoviePlayer2_Sound == 0 || g_MoviePlayer2_Sound->GetStatus() != 1
		|| g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer) != CriMvEasyPlayer::MVEASY_STATUS_PLAYING
		|| crimvply_AudioReset0(g_MoviePlayer2_Player->mvply) == 1)
	{
		return;
	}
	unsigned __int64 sound;
	g_MoviePlayer2_Sound->GetTime(&sound, &unit);
	if (sound < clock)
	{
		// never to before the last update
		const unsigned __int64 to = sound > last ? sound : last;
		g_MoviePlayer2_Timer->Delay(clock - to);
		g_MoviePlayer2_LastClock = to;
	}
}

// one frame: the player moves on; when a frame is due it goes into the frame texture written next
// and the material shows it, the first time the movie is ready the textures are made at its size
// and when it has ended the task goes off
void MoviePlayer2::Update(SlRenderContext& context, void*)
{
#ifdef SASRT_MOBILE
	MoviePlayer2_UpdateHostMovie(context);
	return;
#endif
	if (g_MoviePlayer2_Player != 0 && !g_MoviePlayer2_CriFailed && context.m_deviceLost == 0)
	{
		MoviePlayer2_FollowSound();
		g_MoviePlayer2_Player->SyncMasterTimer(CriMv::ErrorContainer);
		g_MoviePlayer2_Player->executeUpdate(CriMv::ErrorContainer);
		const int status = g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer);
		if (status == 7)
		{
			return;
		}
		if (g_MoviePlayer2_Player->IsNextFrameOnTime(CriMv::ErrorContainer) != 0)
		{
			if (g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex] != SlResPtr<SlTexture>() && context.m_deviceLost == 0)
			{
				SlTextureLock lock;
				g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex]->m_platform.Lock(context, &lock, 0, 0, 2);
				if (lock.m_pBits != 0)
				{
					CriMvPlayerFrameInfo frame;
					if (g_MoviePlayer2_Player->GetFrameOnTimeAsARGB32(reinterpret_cast<unsigned char*>(lock.m_pBits), lock.m_pitch,
						g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex]->m_height * lock.m_pitch, &frame, CriMv::ErrorContainer) != 0)
					{
						MoviePlayer2_CountFrame(frame);
					}
				}
				g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex]->m_platform.Unlock(context, &lock, 0, 0);
				if (g_MoviePlayer2_Material->m_samplers[0] != 0)
				{
					g_MoviePlayer2_Material->m_samplers[0]->SetTexture(context, g_MoviePlayer2_FrameTextures[g_MoviePlayer2_FrameIndex]);
				}
				g_MoviePlayer2_FrameIndex ^= 1;
				g_MoviePlayer2_PostTask->m_enabled = 1;
			}
		}
		else if (status == 3 && g_MoviePlayer2_FrameTextures[0] == SlResPtr<SlTexture>())
		{
			CriError error;
			CriMvStreamingParameters info;
			g_MoviePlayer2_Player->GetMovieInfo(info, error);
			SlTextureCreationParams params;
			params.m_format = 1;
			params.m_compressed = 0;
			params.m_width = info.disp_width;
			params.m_height = info.disp_height;
			params.m_depth = 1;
			params.m_arraySize = 1;
			params.m_cubeMap = 0;
			params.m_renderTarget = 0;
			g_MoviePlayer2_FrameTextures[0] = SlTexture_Create();
			g_MoviePlayer2_FrameTextures[0]->Create(context, params);
			g_MoviePlayer2_FrameTextures[1] = SlTexture_Create();
			g_MoviePlayer2_FrameTextures[1]->Create(context, params);
			g_MoviePlayer2_Player->Resume(error);
		}
		g_MoviePlayer2_Player->Update(CriMv::ErrorContainer);
		if (g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer) == 6 || g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer) == 0)
		{
			g_MoviePlayer2_PostTask->m_enabled = 0;
			MoviePlayer2::ms_bStopped = true;
			MoviePlayer2::ms_bRunning = false;
		}
		else if (g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer) != 1 && g_MoviePlayer2_Player->GetStatus(CriMv::ErrorContainer) != 3)
		{
			MoviePlayer2::ms_bRunning = true;
		}
	}
	else
	{
		MoviePlayer2::ms_bRunning = false;
	}
	if (g_criSmpMv_Heap != 0)
	{
		MoviePlayer2::ms_iPeakMemoryUsgage = criHeap_GetPeakUsedSize(g_criSmpMv_Heap);
	}
}
