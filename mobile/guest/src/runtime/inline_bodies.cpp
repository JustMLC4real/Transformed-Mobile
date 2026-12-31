// Inline functions of the game whose bodies some of its files don't include. Visual C++ finds them in the object of
// another file; clang only makes them where they are used. So they are used here, and the linker finds them in this
// one.
#include "SlCore/Common/SlStringT.h"
#include "SlRender/Common/SlTexture.h"
#include "SlRender/Common/SlTexture.inl"
#include "SeParticle/Common/SeParticleAffectorNode.inl"

// SlTexture::Create
void (SlTexture::*g_slInlineBodies_textureCreate)(
	SlRenderContext&, const SlTextureCreationParams&) = &SlTexture::Create;

// The destructors of the two classes that these are derived from. Without optnone the compiler would take their bodies
// into these ones, and leave nothing for the linker to find.
struct SlInlineBodies_Definition : SeDefinitionParticleAffectorNode
{
	__attribute__((used, optnone, noinline)) ~SlInlineBodies_Definition();
};

SlInlineBodies_Definition::~SlInlineBodies_Definition() {}

struct SlInlineBodies_Instance : SeInstanceParticleAffectorNode
{
	__attribute__((used, optnone, noinline)) ~SlInlineBodies_Instance();
};

SlInlineBodies_Instance::~SlInlineBodies_Instance() {}
