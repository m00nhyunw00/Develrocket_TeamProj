# The Blood 코드 안내

게임 기능별로 C++ 코드를 나누었다. 각 폴더의 README에서 게임 속 역할과 주요 구현을 확인하고, 대표 코드로 바로 이동할 수 있다.

| 폴더 | 주요 내용 |
| --- | --- |
| [Character](Character/) | 플레이어·몬스터·시민의 공통 기반과 캐릭터별 동작 |
| [AbilitySystem](AbilitySystem/) | GAS 기반 공격·스킬, 혈액·탄약 자원과 전투 이펙트 |
| [Components](Components/) | 이동·근접 판정·상호작용·스폰 등 캐릭터와 레벨에 연결하는 기능 |
| [Animation](Animation/) | 이동·조준 애니메이션 데이터와 동작 구간별 이벤트 |
| [Combat](Combat/) | 히트스캔·투사체가 공유하는 헤드샷 규칙 |
| [Projectiles](Projectiles/) | 검기·혈액구·몬스터 발사체의 이동과 명중 처리 |
| [AI](AI/) | 몬스터의 추적·공격 선택, 시민 도주와 순찰 경로 |
| [PCG](PCG/) | 도시의 절차적 배치, 생성 동기화와 내비게이션 갱신 |
| [Framework](Framework/) | 로비·경기 시작·부활·점수·결과를 잇는 게임 흐름 |
| [Network](Network/) | 온라인 방 생성·검색·참가와 세션 정리 |
| [UI](UI/) | 메뉴·직업 선택·HUD·순위표와 게임 상태 연결 |
| [NPC](NPC/) | 로비의 대화·준비·경기 시작 상호작용 |
| [Rendering](Rendering/) | 플레이어별 혈액 감지와 대상 윤곽선 표시 |
| [Audio](Audio/) | 게임 상태에 따른 배경음·환경음과 오디오 제어 |
| [Data](Data/) | 직업·공격·보상 등의 설정 데이터 |
| [Interface](Interface/) | 피격·상호작용 등 여러 대상이 공유하는 호출 규약 |

공통 상태·능력 이름은 [TBGameplayTags](TBGameplayTags.h), 모듈 의존성은 [Develrocket_TeamProj.Build.cs](Develrocket_TeamProj.Build.cs)에 정의한다.

[프로젝트 소개로 돌아가기](../../README.md)
