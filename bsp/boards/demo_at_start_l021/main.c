#include "bsp/keel_bsp.h"
#include "core/entry.h"

int main(void)
{
    int rc = keel_target_run(0u);
    keel_bsp_fatal((keel_err_t)rc);
}
