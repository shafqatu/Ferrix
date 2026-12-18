// SPDX-License-Identifier: GPL-3.0-or-later
package wire

import (
	"math/rand"
	"strings"
	"testing"
	"time"
)

func TestGood(t *testing.T) {
	for _, s := range []string{
		`{"t":"at","x":0.5,"y":1}`, `{"t":"away"}`, `{"t":"draw","id":1,"p":[0.1,0.2,0.3,0.4]}`, `{"t":"ring","id":2,"x":0,"y":0}`,
		`{"t":"note","id":3,"x":0.1,"y":0.1,"s":"Here it is.\nPick A4."}`, `{"t":"clear"}`, `{"t":"ask"}`, `{"t":"move","x":0.1,"y":0.1}`,
		`{"t":"button","n":1,"on":true}`, `{"t":"wheel","x":0,"y":-3}`, `{"t":"key","n":30,"on":true,"s":"a"}`, `{"t":"key","n":57,"on":true,"s":" "}`, `{"t":"key","n":28,"on":false}`,
		`{"t":"file","id":1,"s":"manual.pdf","len":240000}`, `{"t":"file-end","id":1}`, `{"t":"bye"}`, `{"t":"key","n":30,"on":true,"s":"ب"}`,
	} {
		m, err := Parse([]byte(s), Friend)
		if err != nil {
			t.Errorf("%s was refused", s)
			continue
		}
		if raw, err := Encode(m, Friend); err != nil {
			t.Errorf("%s: %v", s, err)
		} else if _, err := Parse(raw, Friend); err != nil {
			t.Errorf("%s came back as %s", s, raw)
		}
	}
	for _, s := range []string{`{"t":"hello","s":"Anna","may":"point"}`, `{"t":"may","may":"use","len":600}`, `{"t":"may","may":"no"}`, `{"t":"paused","on":true}`,
		`{"t":"covered","r":[]}`, `{"t":"covered","r":[0,0,0.5,0.5]}`, `{"t":"size","x":1920,"y":1080}`, `{"t":"bye"}`} {
		m, err := Parse([]byte(s), Helped)
		if err != nil {
			t.Errorf("%s was refused", s)
			continue
		}
		// (an empty list stays one: "nothing is covered any more")
		if raw, err := Encode(m, Helped); err != nil || string(raw) != s {
			t.Errorf("%s came back as %s, %v", s, raw, err)
		}
	}
}

func TestGarbage(t *testing.T) {
	for _, s := range []string{
		"", "{", "null", "[]", "1", `"at"`, `{}`, `{"t":""}`, `{"t":"at"}`, `{"t":"at","x":0.5}`, `{"t":"at","x":2,"y":0}`, `{"t":"at","x":-0.01,"y":0}`,
		`{"t":"at","x":1e999,"y":0}`, `{"t":"at","x":"0","y":0}`, `{"t":"at","x":0,"y":0,"z":1}`, `{"t":"at","x":0,"y":0,"s":"x"}`, `{"t":"at","x":0,"y":0}{"t":"bye"}`,
		`{"t":"run","s":"sh"}`, `{"t":"hello","s":"Sam","may":"use"}`, `{"t":"may","may":"use"}`, `{"t":"paused","on":false}`,
		`{"t":"note","id":1,"x":0,"y":0,"s":""}`, `{"t":"note","id":1,"x":0,"y":0,"s":"` + strings.Repeat("a", 281) + `"}`,
		`{"t":"note","id":1,"x":0,"y":0,"s":"a\u0007"}`, `{"t":"note","id":1,"x":0,"y":0,"s":"a\u202eb"}`, `{"t":"note","id":-1,"x":0,"y":0,"s":"a"}`,
		`{"t":"draw","id":1,"p":[]}`, `{"t":"draw","id":1,"p":[0.1]}`, `{"t":"draw","id":1,"p":[0.1,7]}`, `{"t":"draw","id":1,"p":[` + strings.Repeat("0,", 129) + `0]}`,
		`{"t":"button","n":0,"on":true}`, `{"t":"button","n":4,"on":true}`, `{"t":"button","n":1}`, `{"t":"wheel","x":1000,"y":0}`,
		`{"t":"key","n":0,"on":true}`, `{"t":"key","n":999,"on":true}`, `{"t":"key","n":30,"on":true,"s":"ab"}`, `{"t":"key","n":30,"on":true,"s":"\u001b"}`, `{"t":"key","n":30.5,"on":true}`,
		`{"t":"file","id":1,"s":"../x","len":1}`, `{"t":"file","id":1,"s":".bashrc","len":1}`, `{"t":"file","id":1,"s":"a/b","len":1}`, `{"t":"file","id":1,"s":"-rf","len":1}`,
		`{"t":"file","id":1,"s":"x","len":0}`, `{"t":"file","id":1,"s":"x","len":104857601}`, `{"t":"file","id":1,"s":"x","len":-1}`, `{"t":"file","id":1,"s":"x\u0000y","len":1}`,
		"{\"t\":\"note\",\"id\":1,\"x\":0,\"y\":0,\"s\":\"\xff\xfe\"}", `{"t":"` + strings.Repeat("a", 5000) + `"}`,
	} {
		if m, err := Parse([]byte(s), Friend); err == nil {
			t.Errorf("%.80s was taken: %+v", s, m)
		}
	}
	for _, s := range []string{`{"t":"hello","s":"","may":"see"}`, `{"t":"hello","s":"Anna","may":"all"}`, `{"t":"hello","s":"` + strings.Repeat("a", 41) + `","may":"see"}`,
		`{"t":"may","may":"use","len":6000}`, `{"t":"covered","r":[0,0,1]}`, `{"t":"covered","r":[0,0,1,2]}`, `{"t":"size","x":0,"y":10}`, `{"t":"size","x":1e9,"y":10}`, `{"t":"move","x":0,"y":0}`} {
		if m, err := Parse([]byte(s), Helped); err == nil {
			t.Errorf("%.80s was taken: %+v", s, m)
		}
	}
	// Anything at all: no panic, and what is taken holds to its rule
	r := rand.New(rand.NewSource(7))
	seeds := []string{`{"t":"note","id":3,"x":0.1,"y":0.1,"s":"Here"}`, `{"t":"draw","id":1,"p":[0.1,0.2]}`, `{"t":"key","n":30,"on":true,"s":"a"}`, `{"t":"file","id":1,"s":"a.pdf","len":24}`}
	for i := 0; i < 60000; i++ {
		b := []byte(seeds[r.Intn(len(seeds))])
		for n := r.Intn(6); n >= 0; n-- {
			b[r.Intn(len(b))] = byte(r.Intn(256))
		}
		if m, err := Parse(b, Friend); err == nil && Check(m, Friend) != nil {
			t.Fatalf("%q", b)
		}
	}
}

func TestMeter(t *testing.T) {
	m := Meter{PerSecond: 10, Burst: 20, Rubbish: 3}
	now := time.Now()
	n := 0
	for i := 0; i < 100; i++ {
		if m.Take(1, now) {
			n++
		}
	}
	if n != 20 {
		t.Fatal(n)
	}
	for i := 0; i < 100; i++ {
		now = now.Add(10 * time.Millisecond)
		if m.Take(1, now) {
			n++
		}
	}
	if n < 29 || n > 31 {
		t.Fatal(n)
	}
	if m.Bad() || m.Bad() || m.Bad() || !m.Bad() {
		t.Fatal("rubbish isn't counted")
	}
}
