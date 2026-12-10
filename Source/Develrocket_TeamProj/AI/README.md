# AI — 몬스터 전투와 시민 도주

몬스터·헌터의 추적과 공격 선택, 시민의 위협 감지와 도주를 담당한다. Behavior Tree의 행동 선택을 GAS 공격 실행과 연결하고, 여러 AI가 같은 대상을 공격할 때 공격 순서와 대기 위치를 조정한다.

## 주요 기능

- 거리·우선순위·헌터의 전투 단계에 맞는 스킬을 선택하고, 실제 실행 가능 여부를 확인한 뒤 어빌리티를 호출한다.
- 시민이 시야·소리·피격으로 위협을 인지하고, 놀람과 도주 상태를 전환하며 이동 가능한 도주 목적지를 갱신한다.
- 전투 토큰으로 한 대상에 대한 동시 공격을 제한하고, 공격 종료·취소·대상 변경에 맞춰 권한을 반환한다.
- 순찰 지점 사이의 이동 가능 여부를 비동기 경로 탐색으로 확인하고, 내비게이션이 바뀌면 연결 정보를 다시 구성한다.
- 모든 참가자의 가시성 보고가 유효할 때 화면 밖 AI의 이동 갱신 간격을 늘린다. 보고가 끊기거나 루트 모션·스킬 이동 중이면 원래 간격을 사용한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [BTTask_MonsterSkill.cpp](Tasks/Monster/BTTask_MonsterSkill.cpp) | 조건에 맞는 스킬 선택과 GAS 실행, 전투 토큰 연결 |
| [TBCitizenAIController.cpp](AIControler/NPC/TBCitizenAIController.cpp) | 시민의 위협 기억, 놀람·도주 전환과 흡혈 중 행동 정지 |
| [TBCombatTokenSubsystem.cpp](TBCombatTokenSubsystem.cpp) | 대상별 공격 대기열과 동시 공격 권한 관리 |
| [TBPatrolPointSubsystem.cpp](TBPatrolPointSubsystem.cpp) | 순찰 지점 등록과 경로 연결 구성 |
| [TBAIMovementVisibilitySubsystem.cpp](TBAIMovementVisibilitySubsystem.cpp) | 참가자별 가시성 보고에 따른 이동 갱신 조절 |

## 연결되는 코드

[Character](../Character)의 몬스터·시민을 제어하고, 공격과 스킬의 실제 동작은 [AbilitySystem](../AbilitySystem)의 어빌리티로 실행한다.
