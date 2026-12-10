# Framework — 로비에서 경기 결과까지

직업 선택과 준비, 전장 진입, 사망·부활, 경기 종료와 로비 복귀를 연결한다. 서버가 경기 규칙을 결정하고, 필요한 상태를 참가자에게 공유한다.

## 주요 기능

- 로비의 직업 선택과 준비 상태를 관리하고, 시작 연출 이후 전장으로 이동한다.
- 도시 생성과 참가자 로딩, 안전한 시작 위치 확보를 확인한 뒤 경기 시간을 진행한다.
- PlayerState가 능력과 자원을 소유하여 부활로 캐릭터가 교체되어도 같은 능력 관리 구조를 사용한다.
- 처치·사망·점수·전투 파워를 관리하며, 거점은 단독 점령 완료 후 보상을 지급하고 소모한다.
- 경기 결과와 선택한 직업을 맵 이동 이후에도 이어 주고, 로딩 화면과 로비의 승자 연출을 연결한다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBLobbyManager.cpp](TBLobbyManager.cpp) | 준비 상태와 직업 변경 승인, 시작 연출과 전장 이동 |
| [TBLevelManager.cpp](TBLevelManager.cpp) | 경기 시작 조건, 안전한 배치와 부활, 시간 종료와 승자 결정 |
| [TBPlayerState.cpp](TBPlayerState.cpp) | 능력·자원 소유, 직업 설정, 전투 기록과 점수 보상 |
| [TBCapturePoint.cpp](TBCapturePoint.cpp) | 단독 체류와 경합 판정, 점령 완료·소모 연출 |
| [TBMatchResultSubsystem.cpp](TBMatchResultSubsystem.cpp) | 전장에서 확정한 승자 정보를 보관하고 로비에서 다시 식별 |

## 연결되는 코드

[PCG](../PCG/)의 도시 생성 완료와 [Components](../Components/)의 스폰 기능을 경기 시작·부활에 연결한다. [UI](../UI/)는 복제된 경기 상태와 이벤트를 화면에 표시한다.
[AbilitySystem](../AbilitySystem/)은 PlayerState가 소유한 능력과 자원을 사용하고, [Network](../Network/)는 같은 방에 참가하는 과정을 담당한다.
