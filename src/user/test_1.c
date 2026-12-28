/*
    测试一 基本能力
    1. 测试stdin stdout stderr fprintf的输入输出
    2. 测试exec的传参正确性
*/
#include "help.h"

char tmp1[] = "INPUT: ";
char tmp2[] = "OUTPUT: ";
char input[MAXLEN_STR];

void test(void)
{
    stdout(tmp1, sizeof(tmp1) - 1);
    stdin(input, sizeof(input));
    stdout(tmp2, sizeof(tmp2) - 1);
    stdout(input, (uint32)strlen(input));
    stderr(input, (uint32)strlen(input));
}

void main(int argc, char *argv[])
{
    fprintf(STDOUT, "get %d argument:\n", argc);
    for (int i = 0; i < argc; i++)
        fprintf(STDOUT, "arg %d = %s\n", i, argv[i]);

    test();

    sys_exit(0);
}
