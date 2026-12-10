# Combat — 공통 헤드샷 규칙

히트스캔과 투사체가 같은 기준으로 헤드샷 피해를 계산하도록 설정과 계산 함수를 모았다. 현재 이 폴더는 공격별 헤드샷 허용 여부와 피해 배율을 담당한다.

## 주요 기능

- **공격별 설정:** 헤드샷 허용 여부와 배율을 분리해 같은 판정 규칙을 여러 공격에서 사용한다.
- **대상 확인:** 플레이어의 전신 메시에서 유효한 머리 부위에 맞았는지 확인한 뒤 배율을 적용한다. 다른 부위나 플레이어가 아닌 대상은 기본 피해량을 유지한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBHeadshotSettings.h](TBHeadshotSettings.h) | 공격마다 지정하는 헤드샷 허용 여부와 배율 |
| [TBHeadshotSettings.cpp](TBHeadshotSettings.cpp) | 대상의 머리 명중 여부를 확인하고 최종 피해량 계산 |

## 연결되는 코드

실제 머리 부위 확인은 [TBPlayer](../Character/Player/TBPlayer.cpp)가 맡는다. 계산 함수는 [히트스캔 공격](../AbilitySystem/Abilities/TBGameplayAbility_Hitscan.cpp)과 [투사체](../Projectiles/TBProjectile.cpp)에서 함께 사용한다.
