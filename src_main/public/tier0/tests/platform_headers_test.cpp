#include "tier0/basetypes.h"
#include "tier0/commonmacros.h"
#include <windows.h>

struct ALIGN16 TestAligned16 { char data[16]; };
struct ALIGN32 TestAligned32 { char data[32]; };
static_assert(sizeof(intp) == sizeof(void *), "intp must hold pointers");
static_assert(sizeof(uintp) == sizeof(void *), "uintp must hold pointers");
static_assert(alignof(TestAligned16) == 16, "ALIGN16");
static_assert(alignof(TestAligned32) == 32, "ALIGN32");
static_assert(ALIGN_VALUE(17, 16) == 32, "ALIGN_VALUE");
static_assert(ALIGN_VALUE(16, 16) == 16, "ALIGN_VALUE aligned input");
int main() { int values[4]; return Q_ARRAYSIZE(values) == 4 ? 0 : 1; }
