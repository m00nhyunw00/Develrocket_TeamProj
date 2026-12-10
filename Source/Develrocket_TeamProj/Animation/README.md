# Animation — 동작과 전투 타이밍 연결

캐릭터의 이동 상태를 애니메이션에 전달하고, 공격·무적·은신이 동작의 어느 시점에 실행될지 연결한다. 플레이어와 몬스터의 애니메이션이 실제 판정과 맞물리는 부분을 다룬다.

## 주요 기능

- 이동 속도·방향, 낙하·앉기, 조준 각도를 계산해 애니메이션 블루프린트에 전달한다.
- AnimNotify와 NotifyState로 근접 판정 구간, 무적 구간, 구르기 중 은신 시작과 몬스터의 발사 시점을 지정한다.
- 몽타주 구간마다 허용할 후속 능력과 이동 취소 여부를 설정한다. 실제 전환 여부는 어빌리티에서 판단한다.
- 동작 구간에 맞춰 소리·Niagara 효과를 재생하고, 로컬 플레이어의 전신 메시에서 이펙트가 중복 생성되지 않도록 구분한다.
- 헌터의 총구가 표적을 향하도록 상체 회전을 보정하고, 몬스터의 실제 이동 속도에 맞춰 보행 재생 속도를 계산한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBAnimInstance.cpp](TBAnimInstance.cpp) | 이동·조준 상태 갱신, 헌터의 상체 조준 보정 |
| [ANS_TBMeleeTrace.cpp](ANS_TBMeleeTrace.cpp) | 애니메이션 구간의 시작·끝을 근접 판정에 전달 |
| [ANS_TBInvulnerabilityWindow.cpp](ANS_TBInvulnerabilityWindow.cpp) | 몽타주 재생 인스턴스에 맞춘 무적 구간 처리 |
| [ANS_TBActionCancelWindow.h](Player/ANS_TBActionCancelWindow.h) | 후속 입력으로 동작을 전환할 수 있는 구간 설정 |
| [AN_TBRollStealth.cpp](Player/AN_TBRollStealth.cpp) | 서버의 전신 메시에서 구르기 은신을 한 번만 시작 |

## 연결되는 코드

[Character](../Character)에서 이동·조준 상태를 읽고, [AbilitySystem](../AbilitySystem)의 능력 실행 및 [Components](../Components)의 근접 판정과 연결한다.
