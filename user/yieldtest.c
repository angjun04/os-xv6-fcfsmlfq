// user/fcfs1.c
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"


int
main(int argc, char *argv[]){
  yield();
  printf("yield() 정상 호출됨\n");
  exit(0);
}
