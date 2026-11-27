#pragma once
/* Macros mínimas de teste de host (sem framework). Cada teste é um main() que
 * termina com `return g_fail != 0;`. */
#include <math.h>
#include <stdio.h>

static int g_fail = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            g_fail++;                                                        \
        }                                                                    \
    } while (0)

/* |a - b| <= tol; com NaN em qualquer lado a comparação falha. */
#define CHECK_NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (float)(tol))
