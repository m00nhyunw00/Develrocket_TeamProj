# UI — 메뉴와 전투 정보 표시

방 참가와 직업 선택부터 혈액·탄약·스킬 상태와 경기 순위까지 화면에 전달한다. 전투 로직이 개별 위젯을 직접 갱신하는 대신, HUD가 능력·자원·경기 상태의 변화를 받아 필요한 위젯에 연결한다.

## 주요 기능

- 직업 데이터에 맞는 HUD와 스킬 슬롯을 구성하고, 직업 변경 시 표시를 교체한다.
- 혈액·탄약 속성과 상태 태그를 구독하여 자원, 조준, 무적 시간, 스킬 재사용 대기 상태를 갱신한다.
- 명중 마커와 피격 방향, 낮은 혈액량, 상호작용 대상을 표시해 전투 판단을 돕는다.
- 방 목록·직업 선택·준비 메뉴를 제공하고, 직업 변경은 서버 승인 결과에 따라 화면에 반영한다.
- 점수·처치·사망 기록을 순위표로 보여 주고, 컷신 중에는 전투 UI의 표시 상태를 관리한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBPlayerHUD.cpp](TBPlayerHUD.cpp) | 능력·자원 이벤트 구독, 직업별 HUD 교체, 메뉴와 전투 표시 연결 |
| [TBSkillSlotWidget.cpp](HUD/TBSkillSlotWidget.cpp) | 스킬 아이콘·입력 키·재사용 대기 표시와 준비 완료 알림 |
| [TBDamageIndicatorWidget.cpp](HUD/TBDamageIndicatorWidget.cpp) | 공격받은 방향을 화면에 표시 |
| [TBClassSelectWidget.cpp](Menu/TBClassSelectWidget.cpp) | 직업 목록과 선택 요청, 서버 승인·거절 결과 처리 |
| [TBLeaderboardWidget.cpp](InGame/TBLeaderboardWidget.cpp) | 전달받은 순위와 전투 기록을 행 위젯에 표시 |

## 연결되는 코드

[AbilitySystem](../AbilitySystem/)의 속성·태그 변경과 [Framework](../Framework/)의 직업·경기 상태를 읽어 표시한다.
[Network](../Network/)는 방 목록과 접속 결과를 전달하고, [Data](../Data/)는 직업별 HUD·스킬 구성을 제공한다.
