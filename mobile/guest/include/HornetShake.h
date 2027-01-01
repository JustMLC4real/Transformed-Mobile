// Not in the original: AGES's car shakes as the car it was made after, the Hornet of Daytona USA
// (guest/src/HornetShake.cpp).
#pragma once

namespace SlSimdMath { class SlMatrix4; }

class RacerInfo;

// The shaking of one racer's car. Racer.cpp has it go on with every step of the race, and then turns the car's picture by
// it. Nothing else knows of it: the car drives as it always does.
class HornetShake
{
public:
	HornetShake() : m_place(0.0f) {}

	void Update(const RacerInfo& racer, float metresPerSecond, float seconds);
	void Turn(const RacerInfo& racer, SlSimdMath::SlMatrix4& car) const;

private:
	float m_place; // where in the wave it is
};
