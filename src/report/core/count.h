// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// One round of the counting: the days that are over and aren't counted yet,
// today so far, the weeks that are over, and what's old enough to forget.
#include "gather.h"
#include "store.h"

namespace weekly
{
struct Round
{
    int days = 0, weeks = 0;
    QString why;         // why nothing was counted: "off", "clock"
};
Round count(const Store &store, Gather &gather);
}
