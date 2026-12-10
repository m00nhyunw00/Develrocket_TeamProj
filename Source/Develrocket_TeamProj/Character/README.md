# Character — 플레이어·몬스터·시민의 공통 기반

플레이어 조작과 시점을 구성하고, 전장에 등장하는 캐릭터의 피해·상태·생명주기를 처리한다. 공통 처리는 기반 클래스에 두고, 직업과 NPC 종류에 따라 필요한 행동을 확장한다.

## 주요 기능

- 공통 기반에서 GAS 연결, 서버의 피해 적용, 무적·스턴 처리와 근접 판정 시작·종료를 담당한다.
- 플레이어의 입력을 능력에 연결하고, 소유자가 보는 1인칭 메시와 다른 참가자가 보는 전신 메시를 분리한다. 조준·반동, 구르기 회전, 흡혈·사망 시점도 처리한다.
- 플레이어는 PlayerState의 능력 시스템을 현재 캐릭터에 연결한다. 캐릭터가 교체될 때는 이전 연결과 실행 중인 전투 능력을 정리한다.
- 아마나이는 돌진 중 다른 Pawn을 통과하는 충돌 처리를, 블랙우드는 연사 입력과 강화 상태에 따른 공격·피해 처리를 확장한다.
- 몬스터는 능력·경직·사망과 풀 재사용 상태를 관리한다. 시민은 흡혈 중 상호작용을 잠그고, 남은 혈액 비율에 따라 회복량을 계산한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBCharacterBase.cpp](TBCharacterBase.cpp) | 캐릭터 공통 GAS 연결과 피해·상태 처리 |
| [TBPlayer.cpp](Player/TBPlayer.cpp) | 입력·메시·카메라 구성과 플레이어 전투 연결 |
| [TBAmanai.cpp](Player/TBAmanai.cpp) · [TBBlackwood.cpp](Player/TBBlackwood.cpp) | 공통 플레이어 동작을 직업별로 확장 |
| [TBMonster.cpp](Monster/TBMonster.cpp) | 몬스터 능력 초기화, 경직·사망과 재활성화 |
| [TBCitizen.cpp](Human/TBCitizen.cpp) | 시민 흡혈, 출혈·사망과 상호작용 상태 관리 |

## 연결되는 코드

[AbilitySystem](../AbilitySystem)은 능력별 실행을, [Components](../Components)는 이동·판정·시각 기능을 담당한다. NPC의 목표 선택과 행동 판단은 [AI](../AI)에서 다룬다.
