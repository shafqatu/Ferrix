// SPDX-License-Identifier: GPL-3.0-or-later
package near

import (
	"context"
	"math/rand"
	"strings"
	"testing"
	"time"
)

func TestWords(t *testing.T) {
	if !asks(question("42"), "42") || asks(question("42"), "43") || asks(answer("42", 5), "42") {
		t.Fatal("questions")
	}
	if answered(answer("42", 53319), "42") != 53319 || answered(answer("42", 1), "4") != 0 || answered(question("42"), "42") != 0 {
		t.Fatal("answers")
	}
	r := rand.New(rand.NewSource(3))
	for i := 0; i < 50000; i++ {
		raw := answer("42", 5)
		if i%2 == 0 {
			raw = question("42")
		}
		for n := r.Intn(8); n >= 0; n-- {
			raw[r.Intn(len(raw))] = byte(r.Intn(256))
		}
		raw = raw[:r.Intn(len(raw)+1)]
		asks(raw, "42")
		answered(raw, "42")
	}
}

func TestFind(t *testing.T) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	went := make(chan error, 1)
	go func() { went <- Answer(ctx, "42", 53319) }()
	select {
	case err := <-went:
		t.Skip("no network to try it on: ", err)
	case <-time.After(200 * time.Millisecond):
	}
	if got := Find(ctx, "42"); len(got) == 0 || !strings.HasSuffix(got[0], ":53319") {
		t.Fatal(got)
	}
	if got := Find(ctx, "43"); len(got) != 0 {
		t.Fatal(got)
	}
	cancel()
	time.Sleep(50 * time.Millisecond)
	if got := Find(context.Background(), "42"); len(got) != 0 {
		t.Fatal("answered after the end: ", got)
	}
}

func TestLocal(t *testing.T) {
	for a, want := range map[string]bool{"192.168.1.20:53319": true, "10.0.2.15:1": true, "169.254.3.4:1": true, "8.8.8.8:53": false, "x:1": false, "10.0.0.1": false, "10.0.0.1:0": false} {
		if Local(a) != want {
			t.Error(a)
		}
	}
}
