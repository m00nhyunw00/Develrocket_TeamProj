# AbilitySystem — 공격·스킬과 전투 자원

플레이어와 몬스터의 공격·스킬을 GAS(Gameplay Ability System)로 구현한다. 비용·쿨다운·상태 제한을 공통으로 처리하면서, 검격·사격·충전 공격처럼 실행 방식이 다른 능력을 확장한다.

## 주요 기능

- **공통 액션과 공격:** 1·3인칭 몽타주, 비용과 쿨다운, 명중 대상 확인을 공유한다. 플레이어의 공격은 로컬 예측으로 입력에 반응하고, 서버에서 피해를 확정한다.
- **직업별 능력:** 아마나이의 검격·돌진·검기, 블랙우드의 연사·강화, 크로우의 구르기·충전 혈액구를 처리한다. 연사 입력은 기존 단발 공격을 반복 호출하고, 혈액구는 충전량에 따라 크기·피해·기절 시간이 달라진다.
- **혈액과 탄약:** AttributeSet으로 자원을 관리하고 흡혈·재장전과 연결한다. 재장전 완료 시 남은 혈액과 탄창 여유를 다시 계산해 채울 수 있는 만큼만 장전한다.
- **몬스터 전투:** 도약·돌진·독침·원거리 연사와 헌터의 검·총기·회피 능력을 구현한다. AI가 고른 공격을 실제 행동으로 실행하는 부분이다.
- **전투 연출:** GameplayCue에서 총구·궤적·검 트레일·잔상·피격 표현을 처리한다. 공통 재생 로직과 캐릭터별 이펙트 설정을 분리한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBAbilitySystemComponent.cpp](TBAbilitySystemComponent.cpp) | 태그 기반 입력 전달, 능력 부여·제거, 서버의 행동 전환 처리 |
| [TBGameplayAbility_Attack.cpp](Abilities/TBGameplayAbility_Attack.cpp) | 공격별 피해량 확정, 공통 명중 조건과 쿨다운·연출 연결 |
| [TBGameplayAbility_AutoFire.cpp](Abilities/Player/TBGameplayAbility_AutoFire.cpp) | 입력을 유지하는 동안 단발 공격을 요청하고, 해제·중단 시 예약 정리 |
| [TBGameplayAbility_Reload.cpp](Abilities/Player/TBGameplayAbility_Reload.cpp) | 완료 시점의 자원으로 혈액 소모량과 탄약 충전량 계산 |
| [TBGameplayCue_AttackVisual.cpp](GameplayCues/TBGameplayCue_AttackVisual.cpp) | 시점별 공격 이펙트 생성과 지속 효과의 종료 처리 |

## 연결되는 코드

근접 판정은 [Components](../Components/), 발사 이후의 이동·충돌은 [Projectiles](../Projectiles/)와 연결한다. 직업 설정과 초기 능력 목록은 [Data](../Data/)에서 가져온다.
