# xv6-riscv MLFQ Scheduler

> 한양대학교 운영체제 Project 01 - FCFS & MLFQ 스케줄러 구현
> 강수용 교수님의 강의(성준모 조교님)을 수강하며 학습한 내용을 정리하였습니다.

## 개요

xv6-riscv 운영체제의 기본 Round-Robin 스케줄러를 확장하여, **FCFS(First-Come First-Served)**와 **MLFQ(Multi-Level Feedback Queue)** 두 가지 스케줄링 모드를 구현하고 시스템 콜을 통해 런타임에 전환할 수 있도록 하였다.

## 스케줄링 모드

### 1. FCFS 모드 (기본)

- `schedmode = 0` (부팅 시 기본값)
- 전체 프로세스 테이블을 순회하며 **PID가 가장 작은 RUNNABLE 프로세스**를 선택하여 실행
- 비선점형(non-preemptive)이 아닌, 타이머 인터럽트에 의해 `yield()`가 호출되지만 다시 같은 프로세스가 선택될 가능성이 높음
- MLFQ 관련 필드(`qlevel`, `qticks`, `priority`)는 `-1`로 비활성화

### 2. MLFQ 모드

- `schedmode = 1` (`mlfqmode()` 시스템 콜로 전환)
- 3단계 피드백 큐 (L0, L1, L2) 구조

#### 큐 구조 및 타임 퀀텀

| 레벨 | 타임 퀀텀 | 스케줄링 방식 |
|------|-----------|--------------|
| L0 | 1 틱 | FIFO (선입선출) |
| L1 | 3 틱 | FIFO (선입선출) |
| L2 | 5 틱 | Priority 기반 (높은 값 우선, 0~3) |

#### 동작 원리

1. **새 프로세스 진입**: L0 큐에 `priority=3`, `qticks=0`으로 삽입
2. **타임 퀀텀 소진**: 해당 레벨의 타임 퀀텀을 모두 소진하면 다음 레벨로 강등
   - L0 (1틱 소진) -> L1
   - L1 (3틱 소진) -> L2
   - L2 (5틱 소진) -> priority 1 감소 (최소 0)
3. **L2 큐 스케줄링**: 큐 내에서 `priority` 값이 가장 큰 프로세스를 우선 선택
4. **Priority Boosting**: 50틱마다 모든 프로세스를 L0으로 이동시키고 `priority=3`, `qticks=0`으로 리셋 (starvation 방지)

#### 큐 자료구조

원형 배열 큐(circular array queue)를 사용하며, 크기는 `NPROC(64)`이다.

```c
struct proc *q[3][NPROC];  // 3개 레벨, 각각 NPROC 크기
int head[3], tail[3];       // 각 큐의 head/tail 인덱스
```

`dequeue()` 시 RUNNABLE이 아닌 프로세스(ZOMBIE, SLEEPING 등)는 자동으로 건너뛴다.

## 추가된 시스템 콜

| 시스템 콜 | 번호 | 설명 |
|-----------|------|------|
| `getlev()` | 22 | 현재 프로세스의 큐 레벨 반환 (FCFS 모드 시 99) |
| `setpriority(pid, priority)` | 23 | 지정 프로세스의 priority 설정 (0~3, 범위 외 시 -2 반환) |
| `mlfqmode()` | 24 | MLFQ 모드로 전환 (이미 MLFQ면 -1 반환) |
| `fcfsmode()` | 25 | FCFS 모드로 전환 (이미 FCFS면 -1 반환) |
| `yield()` | 26 | 현재 프로세스가 자발적으로 CPU 양보 |

## 수정된 파일

### 커널

| 파일 | 변경 내용 |
|------|----------|
| `kernel/proc.h` | `struct proc`에 `qlevel`, `qticks`, `priority` 필드 추가 |
| `kernel/proc.c` | 스케줄러 로직 전면 재작성, 큐 관리 함수, 시스템 콜 핸들러 구현 |
| `kernel/syscall.h` | 시스템 콜 번호 정의 (22~26) |
| `kernel/syscall.c` | 시스템 콜 테이블에 새 엔트리 등록 |
| `kernel/sysproc.c` | `sys_getlev`, `sys_setpriority`, `sys_mlfqmode`, `sys_fcfsmode`, `sys_yield` 래퍼 함수 |
| `kernel/defs.h` | 새 함수 프로토타입 선언 |

### 유저

| 파일 | 변경 내용 |
|------|----------|
| `user/user.h` | 유저 레벨 시스템 콜 프로토타입 선언 |
| `user/usys.pl` | 시스템 콜 스텁 생성 스크립트에 엔트리 추가 |
| `user/test.c` | FCFS/MLFQ 통합 테스트 프로그램 |
| `user/yieldtest.c` | `yield()` 시스템 콜 테스트 프로그램 |

## 빌드 및 실행

```bash
make clean
make qemu
```

> `Makefile`에서 `CPUS := 1`로 설정되어 단일 CPU 환경에서 동작한다.

### 테스트 실행

xv6 셸에서:

```
$ test
```

테스트 프로그램은 다음을 순서대로 수행한다:
1. **[Test 1]** FCFS 모드에서 4개 자식 프로세스 생성 후 실행 순서 확인
2. `fcfsmode()` 호출 (이미 FCFS이므로 실패 확인)
3. `mlfqmode()` 호출로 MLFQ 모드 전환
4. **[Test 2]** MLFQ 모드에서 4개 자식 프로세스의 L0~L2 히트 카운트 측정

## 구현 세부사항

### 모드 전환 처리

- **FCFS -> MLFQ** (`mlfqmode()`): 모든 RUNNABLE 프로세스를 L0 큐에 배치, priority=3으로 초기화, boosting 타이머 리셋
- **MLFQ -> FCFS** (`fcfsmode()`): 모든 큐를 비우고 프로세스의 MLFQ 관련 필드를 -1로 초기화

### sleep/wakeup 처리

프로세스가 `sleep()`에 들어갈 때 `qticks = -1`로 리셋한다. 깨어나 RUNNABLE이 되면 스케줄러가 `qticks < 0`을 감지하여 현재 `qlevel`의 큐에 새로 삽입한다. 이를 통해 I/O 바운드 프로세스가 공정하게 처리된다.
