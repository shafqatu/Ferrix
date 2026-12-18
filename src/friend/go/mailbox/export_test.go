// SPDX-License-Identifier: GPL-3.0-or-later
package mailbox

import "time"

var real = append([]time.Duration(nil), backoff...)

// Backoff: the waits a release has
func Backoff() []time.Duration { return real }

// SetBackoff makes the waits short for a test; the result puts them back.
func SetBackoff(d ...time.Duration) func() {
	old := backoff
	backoff = d
	return func() { backoff = old }
}
