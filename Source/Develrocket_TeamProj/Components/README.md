# Components — 이동·판정·연출을 나눈 기능 단위

캐릭터와 레벨에 붙여 사용하는 기능을 모은다. 근접 판정, 흡혈 대상 탐색, 은신, NPC 생성처럼 서로 다른 역할을 컴포넌트로 나누어 관리한다.

## 주요 기능

- 상태 태그에 따른 이동 제한·조준 감속을 적용하고, 검의 이전·현재 위치와 회전을 보간해 빠른 공격의 판정 누락을 보완한다. 같은 판정 구간에서는 중복 피격을 막는다.
- 화면에서 흡혈할 대상을 찾고 서버에서도 대상을 다시 탐색한다. 회복 컴포넌트는 전달받은 회복량을 GAS에 적용한다.
- 은신 상태와 해제 조건, 플레이어별 윤곽선·체력바, 공격 잔상과 점수 보상의 혈액 흡수 연출을 처리한다.
- 태양 방향과 가림 여부에 따른 햇빛 피해, 낮밤·참가자 수에 따른 NPC 생성과 풀 반환을 관리한다.
- 각 플레이어의 화면에 보이는 AI를 서버에 보고하여 화면 밖 AI의 이동 갱신 조정에 사용한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBMeleeTraceComponent.cpp](TBMeleeTraceComponent.cpp) | 검의 이동·회전 보간, 검사 횟수 제한과 중복 피격 방지 |
| [TBInteractionComponent.cpp](TBInteractionComponent.cpp) | 시점 기반 대상 탐색과 서버 재탐색 |
| [TBStealthComponent.cpp](TBStealthComponent.cpp) | 은신 시작·해제, 상태 복제와 시각 전환 |
| [DaySystemComponent.cpp](DaySystemComponent.cpp) · [TBSpawnManagerComponent.cpp](TBSpawnManagerComponent.cpp) | 햇빛 피해와 주야간 NPC 생성·재사용 |
| [TBAIVisibilityReporterComponent.cpp](TBAIVisibilityReporterComponent.cpp) | 플레이어별 화면 내 AI 목록을 서버에 전달 |

## 연결되는 코드

[Character](../Character)와 [Framework](../Framework)가 컴포넌트를 사용한다. 전투는 [AbilitySystem](../AbilitySystem), AI 이동 갱신은 [AI](../AI), 윤곽선 표시는 [Rendering](../Rendering)과 연결한다.
