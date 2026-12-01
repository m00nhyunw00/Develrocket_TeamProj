#include "Framework/TBStartBoomCameraShake.h"

#include "Shakes/PerlinNoiseCameraShakePattern.h"

namespace
{
	// FPerlinNoiseShaker는 생성자가 있어 중괄호 초기화가 안 됨 → 두 값만 채우는 도우미
	void SetShaker(FPerlinNoiseShaker& Shaker, float Amplitude, float Frequency)
	{
		Shaker.Amplitude = Amplitude;
		Shaker.Frequency = Frequency;
	}
}

UTBStartBoomCameraShake::UTBStartBoomCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 같은 순간에 두 번 걸려도 겹쳐서 과하게 흔들리지 않게
	bSingleInstance = true;

	// 부모(UDefaultCameraShakeBase)가 루트 패턴을 Perlin 노이즈로 만들어 둠
	UPerlinNoiseCameraShakePattern* Pattern = Cast<UPerlinNoiseCameraShakePattern>(GetRootShakePattern());
	if (!Pattern)
	{
		return;
	}

	// 시간: 바로 최대 세기 → 0.6초 동안 잦아듦
	Pattern->Duration = 0.6f;
	Pattern->BlendInTime = 0.0f;
	Pattern->BlendOutTime = 0.45f;

	// 위치(cm): 위아래로 크게, 좌우는 조금
	SetShaker(Pattern->X, 2.0f, 25.0f);
	SetShaker(Pattern->Y, 4.0f, 25.0f);
	SetShaker(Pattern->Z, 8.0f, 30.0f);

	// 회전(도): 고개가 튀는 느낌
	SetShaker(Pattern->Pitch, 2.5f, 22.0f);
	SetShaker(Pattern->Yaw, 1.0f, 18.0f);
	SetShaker(Pattern->Roll, 1.5f, 20.0f);

	SetShaker(Pattern->FOV, 0.0f, 0.0f);
}
