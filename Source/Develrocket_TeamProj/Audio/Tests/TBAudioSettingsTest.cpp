#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/TBAnnouncementSet.h"
#include "Audio/TBAudioSettings.h"
#include "GameplayCueManager.h"
#include "GameplayCueSet.h"
#include "AbilitySystemGlobals.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundBase.h"
#include "TBGameplayTags.h"
#include "UI/TBButtonSoundStyle.h"

// TB Audio 설정의 알림·환경음 에셋과 사운드 GameplayCue가 실제로 연결돼 있는지 확인
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBAudioSettingsTest, "Develrocket.Audio.SoundAssetsResolve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBAudioSettingsTest::RunTest(const FString& Parameters)
{
	const UTBAudioSettings* Settings = GetDefault<UTBAudioSettings>();

	const UTBAnnouncementSet* Announcements = Settings->Announcements.LoadSynchronous();
	if (!TestNotNull(TEXT("Announcements asset loads"), Announcements))
	{
		return false;
	}

	const auto CheckAnnouncement = [this](const TCHAR* Label, const FTBAnnouncement& Announcement)
	{
		TestTrue(FString::Printf(TEXT("%s has sounds"), Label), !Announcement.Sounds.IsEmpty());
		for (const USoundBase* Sound : Announcement.Sounds)
		{
			TestNotNull(FString::Printf(TEXT("%s sound is valid"), Label), Sound);
		}
	};
	CheckAnnouncement(TEXT("MatchStart"), Announcements->MatchStart);
	CheckAnnouncement(TEXT("TimeWarning"), Announcements->TimeWarning);
	CheckAnnouncement(TEXT("CountdownTick"), Announcements->CountdownTick);
	CheckAnnouncement(TEXT("TimeUp"), Announcements->TimeUp);
	CheckAnnouncement(TEXT("Winner"), Announcements->Winner);
	CheckAnnouncement(TEXT("Nightfall"), Announcements->Nightfall);
	CheckAnnouncement(TEXT("Daybreak"), Announcements->Daybreak);

	for (const TPair<ETBMusicState, TSoftObjectPtr<USoundBase>>& Pair : Settings->AmbienceByState)
	{
		TestNotNull(FString::Printf(TEXT("Ambience %d loads"), static_cast<int32>(Pair.Key)), Pair.Value.LoadSynchronous());
	}

	const UTBButtonSoundStyle* ButtonStyle = LoadObject<UTBButtonSoundStyle>(nullptr,
		TEXT("/Game/_Game/Audio/UI/DA_ButtonSounds_Default.DA_ButtonSounds_Default"));
	if (TestNotNull(TEXT("Default button sound style loads"), ButtonStyle))
	{
		// hover는 공포 톤에 맞춰 일부러 무음, 클릭만 필수
		TestNotNull(TEXT("Button pressed sound"), ButtonStyle->PressedSound.GetResourceObject());
	}

	// 사운드 Cue BP가 Cue 매니저에 등록돼 태그로 찾아지는지
	UGameplayCueManager* CueManager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	if (TestNotNull(TEXT("GameplayCue manager"), CueManager))
	{
		CueManager->InitializeRuntimeObjectLibrary();
		const UGameplayCueSet* CueSet = CueManager->GetRuntimeCueSet();
		const FGameplayTag CueTags[] = { TBGameplayTags::GameplayCue_Player_Stealth, TBGameplayTags::GameplayCue_Player_BloodPulse,
			TBGameplayTags::GameplayCue_Player_SunBurn, TBGameplayTags::GameplayCue_Player_DamageTaken,
			TBGameplayTags::GameplayCue_Monster_Boom };
		for (const FGameplayTag& Tag : CueTags)
		{
			TestTrue(FString::Printf(TEXT("%s has a cue notify"), *Tag.ToString()),
				CueSet && CueSet->GameplayCueDataMap.Contains(Tag));
		}
	}
	return true;
}

#endif
