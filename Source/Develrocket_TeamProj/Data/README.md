# Data — 직업·전투·UI 설정

직업별로 달라지는 설정과 게임 규칙에 사용하는 데이터 형식을 정의한다. 현재 혈액·점수 같은 진행 상태와 고정 설정을 구분하고, 캐릭터·능력·UI가 같은 직업 데이터를 참조하도록 구성한다.

## 주요 기능

- 직업 데이터 에셋에 캐릭터 클래스, 시작 능력, 초기 자원 효과, 공격 피해·간격·쿨다운과 HUD 구성을 모은다.
- 스킬 아이콘·입력 키와 쿨다운·활성 태그를 연결하고, 직업 가이드의 제목·설명·이미지를 정의한다.
- 실제 피해에 따른 전투 파워 획득·감소·공격력 보너스 설정과, 보상 종류별 혈액 조각·점수 설정을 분리한다.
- 직업 변경 요청의 승인·거절 사유를 공통 결과 형식으로 전달한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBCharacterClassData.h](TBCharacterClassData.h) | 직업별 캐릭터·능력·공격·HUD 설정을 담는 데이터 에셋 |
| [TBSkillUIInfo.h](TBSkillUIInfo.h) · [TBGuideEntry.h](TBGuideEntry.h) | 스킬 상태 표시와 직업 가이드 항목 |
| [TBPowerGaugeSettings.h](TBPowerGaugeSettings.h) | 전투 파워의 획득·감소와 피해 보너스 설정 |
| [TBScoreInitRow.h](TBScoreInitRow.h) | 보상 종류별 혈액 조각 수와 조각당 점수 |
| [TBClassChangeTypes.h](TBClassChangeTypes.h) | 직업 변경 요청 결과 구분 |

## 연결되는 코드

[Framework](../Framework)에서 직업 설정과 경기 규칙을 적용하고, [UI](../UI)에서 스킬 상태와 가이드 정보를 표시한다.
