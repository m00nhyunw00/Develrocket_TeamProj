# Audio — 경기 흐름에 맞춘 배경음과 알림

메인 메뉴·로비·전장의 상태에 따라 배경음과 환경음을 전환한다. 각 클라이언트의 오디오 관리자가 경기·낮밤 이벤트를 구독하여 소리를 재생하고, 사용할 음원은 설정과 데이터 에셋으로 분리한다.

## 주요 기능

- 배경음 상태가 바뀔 때 곡을 페이드 전환하고, 같은 환경음이 이어지면 끊지 않는다.
- Audio Modulation으로 분류별 볼륨과 연출 중 배경음 감소를 처리하며, 중첩된 연출이 모두 끝나면 음량을 복구한다.
- 경기 시작·남은 시간·종료·승자 발표와 낮밤 전환을 알림 소리로 전달한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBAudioSubsystem.cpp](TBAudioSubsystem.cpp) | 월드 상태 구독, 음악·환경음 전환, 볼륨과 알림 재생 |
| [TBAudioSettings.h](TBAudioSettings.h) | 상태별 음원과 볼륨 버스·믹스, 알림 데이터 설정 |
| [TBAnnouncementSet.h](TBAnnouncementSet.h) | 경기·낮밤 상황별로 함께 재생할 알림 소리 묶음 |

## 연결되는 코드

[Framework](../Framework/)의 경기·엔딩 상태와 [Components](../Components/)의 낮밤 변화를 구독한다.
발소리와 공격·피격 같은 순간 효과음은 [Animation](../Animation/)과 [AbilitySystem](../AbilitySystem/)의 노티파이·GameplayCue에서 처리한다.
