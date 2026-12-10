# Interface — 서로 다른 액터를 연결하는 공통 규칙

전투·상호작용·오브젝트 풀에서 사용하는 공통 호출 방식을 정의한다. 호출하는 쪽은 요청을 전달하고, 플레이어·몬스터·시민 등 구현하는 쪽에서 각자의 상태에 맞게 처리한다.

## 주요 기능

- 애니메이션이 실행된 메시를 함께 전달해 근접 판정의 시작·종료를 요청한다.
- 피해량·공격자·명중 정보를 전달하고, 대상이 공격을 받아들였는지 결과를 돌려받는다.
- 상호작용 가능 여부와 안내 문구, 사용할 능력·몽타주, 시작·완료·취소 처리를 구분한다.
- 풀에서 꺼내거나 반환할 때 실행할 상태 복구·정리와 피격 데칼 제거를 공통 호출로 묶는다.

## 살펴볼 코드

| 파일 | 역할 |
| --- | --- |
| [TBCombatInterface.h](TBCombatInterface.h) | 애니메이션과 근접 판정의 시작·종료 연결 |
| [TBHitInterface.h](TBHitInterface.h) | 공격 정보 전달과 적중 수락 결과 |
| [TBInteractInterface.h](TBInteractInterface.h) | 상호작용 조건·실행·취소와 연출 정보 |
| [TBPoolInterface.h](TBPoolInterface.h) | 풀 활성화·반환 시 상태 복구와 정리 |

## 연결되는 코드

[Character](../Character)가 캐릭터별 처리를 구현하고, [Animation](../Animation)과 [Components](../Components)에서 이 인터페이스를 통해 판정·상호작용·재사용을 요청한다.
