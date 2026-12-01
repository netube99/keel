#include "app/app.h"
#include "bsp/bsp.h"

int main(void)
{
    int rc = app_run(0u);
    bsp_fatal((keel_err_t)rc);
}
