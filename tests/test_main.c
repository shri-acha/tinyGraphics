#include "tiny_test.h"

TT_MAIN_DEFINE

void run_core_tests(void);
void run_display_backend_tests(void);
void run_ssd1306_tests(void);

int main(void) {
    run_core_tests();
    run_display_backend_tests();
    run_ssd1306_tests();
    TT_SUMMARY();
}
