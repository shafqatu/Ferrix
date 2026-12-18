// SPDX-License-Identifier: GPL-3.0-or-later
package proof

import (
	"bytes"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"testing"
)

func pair(t *testing.T, a, b string) (*Exchange, *Exchange) {
	t.Helper()
	x, y := New(a, NewSide()), New(b, NewSide())
	if err := x.Finish(y.Start()); err != nil {
		t.Fatal(err)
	}
	if err := y.Finish(x.Start()); err != nil {
		t.Fatal(err)
	}
	return x, y
}

func TestRightCode(t *testing.T) {
	x, y := pair(t, "42-teapot-lantern-anchor", "42-teapot-lantern-anchor")
	box, err := x.Seal("version", []byte("hello"))
	if err != nil {
		t.Fatal(err)
	}
	got, err := y.Open(x.Side(), "version", box)
	if err != nil || string(got) != "hello" {
		t.Fatalf("%q %v", got, err)
	}
	// A note is for its phase and from its side only
	if _, err := y.Open(x.Side(), "0", box); err != ErrWrong {
		t.Fatal("opened in another phase")
	}
	if _, err := y.Open("ffffffffff", "version", box); err != ErrWrong {
		t.Fatal("opened as another side's")
	}
	if _, err := x.Open(x.Side(), "version", box); err != ErrWrong {
		t.Fatal("a side's own note sent back to it was taken")
	}
}

func TestWrongCode(t *testing.T) {
	for _, other := range []string{"42-teapot-lantern-apple", "43-teapot-lantern-anchor", "42-lantern-teapot-anchor", ""} {
		x, y := pair(t, "42-teapot-lantern-anchor", other)
		box, _ := x.Seal("version", []byte("hello"))
		if _, err := y.Open(x.Side(), "version", box); err != ErrWrong {
			t.Fatalf("%q was taken", other)
		}
	}
}

func TestSecondTry(t *testing.T) {
	x := New("42-teapot-lantern-anchor", NewSide())
	wrong, right := New("42-apple-lantern-anchor", NewSide()), New("42-teapot-lantern-anchor", NewSide())
	if err := x.Finish(wrong.Start()); err != nil {
		t.Fatal(err)
	}
	if err := x.Finish(right.Start()); err != ErrUsed {
		t.Fatalf("a second try was taken: %v", err)
	}
	if err := right.Finish(x.Start()); err != nil {
		t.Fatal(err)
	}
	box, _ := right.Seal("version", []byte("hello"))
	if _, err := x.Open(right.Side(), "version", box); err != ErrWrong {
		t.Fatal("the right code opened a dead one")
	}
}

// The meeting point stands in the middle and proves itself to each side with
// keys of its own: without the code neither side opens its notes.
func TestSwappedKey(t *testing.T) {
	x, y := New("42-teapot-lantern-anchor", NewSide()), New("42-teapot-lantern-anchor", NewSide())
	m1, m2 := New("42-guess", y.Side()), New("42-guess", x.Side())
	if err := x.Finish(m1.Start()); err != nil {
		t.Fatal(err)
	}
	if err := y.Finish(m2.Start()); err != nil {
		t.Fatal(err)
	}
	_ = m1.Finish(x.Start())
	_ = m2.Finish(y.Start())
	box, _ := x.Seal("version", []byte("hello"))
	if _, err := m1.Open(x.Side(), "version", box); err != ErrWrong {
		t.Fatal("the one in the middle read a note")
	}
	forged, _ := m2.Seal("version", []byte("hello"))
	if _, err := y.Open(x.Side(), "version", forged); err != ErrWrong {
		t.Fatal("the one in the middle passed for the other side")
	}
	// And passing a note on changed
	box[len(box)-1] ^= 1
	if _, err := y.Open(x.Side(), "version", box); err != ErrWrong {
		t.Fatal("a changed note was opened")
	}
}

func TestGarbage(t *testing.T) {
	long := bytes.Repeat([]byte("a"), 1<<20)
	point := func(b []byte) []byte {
		out, _ := json.Marshal(pakeBody{V1: hex.EncodeToString(b)})
		return out
	}
	zeros, ones := make([]byte, 33), bytes.Repeat([]byte{0xff}, 33)
	zeros[0], ones[0] = 'S', 'S'
	for i, b := range [][]byte{nil, []byte("{"), []byte(`{"pake_v1":3}`), []byte(`{"pake_v1":"zz"}`), []byte(`{"pake_v1":""}`), long,
		point(zeros), point(ones), point(zeros[:20]), point(append(zeros, zeros...))} {
		e := New("42-teapot-lantern-anchor", NewSide())
		if err := e.Finish(b); err == nil {
			// (a message with a wrong point may be taken here; no note opens then)
			if _, err := e.Open("ffffffffff", "version", make([]byte, 64)); err != ErrWrong {
				t.Fatalf("garbage %d proved something", i)
			}
		}
	}
	for i := 0; i < 200; i++ {
		b := make([]byte, 33)
		_, _ = rand.Read(b)
		b[0] = 'S'
		_ = New("42-teapot-lantern-anchor", NewSide()).Finish(point(b))
	}
	x, y := pair(t, "1-a-b-c", "1-a-b-c")
	for _, b := range [][]byte{nil, {1}, make([]byte, 39), make([]byte, 40), long} {
		if _, err := x.Open(y.Side(), "version", b); err != ErrWrong {
			t.Fatal("garbage was opened")
		}
	}
}

// Before the other side's message there are no keys
func TestTooEarly(t *testing.T) {
	e := New("1-a-b-c", NewSide())
	if _, err := e.Seal("version", nil); err != ErrEarly {
		t.Fatal(err)
	}
	if _, err := e.Open("x", "version", make([]byte, 64)); err != ErrEarly {
		t.Fatal(err)
	}
	e.Forget()
	if err := e.Finish(New("1-a-b-c", NewSide()).Start()); err != ErrUsed {
		t.Fatal(err)
	}
}
