#include "mgs1_disc_change.h"
#include "mgs1_disc_change.h"

typedef char DoorbellMatches[(MGS1_DISC_CHANGE_DOORBELL == 0x80200000u) ? 1 : -1];
typedef char SlotZeroMatches[(MGS1_DISC_CHANGE_REQUEST(0x8012F110u, 0) == 0x4B12F110u) ? 1 : -1];
typedef char SlotOneMatches[(MGS1_DISC_CHANGE_REQUEST(0xA0137A28u, 1) == 0x4B337A28u) ? 1 : -1];
typedef char RequestTagMatches[((MGS1_DISC_CHANGE_REQUEST(0x1FFFFFu, 1)
    & MGS1_DISC_CHANGE_TAG_MASK) == MGS1_DISC_CHANGE_TAG) ? 1 : -1];

int main(void)
{
    return 0;
}
