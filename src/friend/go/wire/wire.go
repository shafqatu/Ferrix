// SPDX-License-Identifier: GPL-3.0-or-later

// Package wire is everything the two computers may say to each other once they
// are connected (../../CONTRACT.md, "What the two may say"): short JSON
// messages on one ordered data channel, each with "t" for its kind. A message
// that isn't exactly one of these is dropped and counted; too many of those,
// or too much at once, ends the visit. friendwire.cpp (the desktop's side) and
// the help page check the same things again.
package wire

import (
	"bytes"
	"encoding/json"
	"errors"
	"io"
	"math"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"
)

const (
	MaxMessage = 4096
	MaxName    = 40
	MaxText    = 280
	MaxPoints  = 64
	MaxRects   = 8
	MaxFile    = 100 << 20
	MaxChunk   = 16 * 1024
	// Highest evdev code of a keyboard's ordinary keys (KEY_MICMUTE is 248)
	MaxKey = 248
)

var ErrBad = errors.New("not a message of ours")

// Message is one of either side's. Which fields belong to which kind is in
// kinds below; a field that doesn't belong makes it a bad one.
type Message struct {
	T string `json:"t"`

	X *float64 `json:"x,omitempty"` // 0 … 1 of the picture
	Y *float64 `json:"y,omitempty"`
	// draw: a line's points, x and y by turns; from 0 to 1
	P []float64 `json:"p,omitempty"`
	// draw, note, file: its number
	ID *int `json:"id,omitempty"`
	// note's words, hello's name, file's name, a key's letter
	S *string `json:"s,omitempty"`
	// button: 1 left, 2 middle, 3 right; key: evdev code
	N *int `json:"n,omitempty"`
	// button, key: down; paused: is
	On *bool `json:"on,omitempty"`
	// may: see, point, use; hello: which of them
	May string `json:"may,omitempty"`
	// may use: for so many seconds more; file: its bytes
	Len *int64 `json:"len,omitempty"`
	// covered: rectangles, x y w h by turns
	R []float64 `json:"r,omitzero"`
}

type rule struct {
	fields string // of x y p i s n o m l r: must be there; "+" before one: may be
	check  func(*Message) bool
}

func unit(v *float64) bool { return v != nil && !math.IsNaN(*v) && *v >= 0 && *v <= 1 }

// Plain words: no control signs, no signs that turn the text round
func words(s string, most int, lines bool) bool {
	if !utf8.ValidString(s) || utf8.RuneCountInString(s) > most || strings.TrimSpace(s) == "" {
		return false
	}
	for _, r := range s {
		if r == '\n' && lines {
			continue
		}
		if unicode.IsControl(r) || r == 0xFFFD || (r >= 0x202A && r <= 0x202E) || (r >= 0x2066 && r <= 0x2069) || r == 0x200E || r == 0x200F || r == 0x2028 || r == 0x2029 {
			return false
		}
	}
	return true
}

// A file's name: one plain name, not hidden, no way out of its folder
func FileName(s string) bool {
	return words(s, 120, false) && !strings.ContainsAny(s, "/\\\x00") && !strings.HasPrefix(s, ".") && !strings.HasPrefix(s, "-") && s == strings.TrimSpace(s)
}

// Name of a person, as typed
func Name(s string) bool { return words(s, MaxName, false) && !strings.Contains(s, "<") }

func at(m *Message) bool { return unit(m.X) && unit(m.Y) }
func id(m *Message) bool { return m.ID != nil && *m.ID >= 0 && *m.ID < 1<<20 }

// What the friend may say.
var Friend = map[string]rule{
	"at":    {"xy", at},   // the pointer is here
	"away":  {"", nil},    // the pointer left the picture
	"draw":  {"ip", line}, // more of a line
	"ring":  {"xyi", at},  // a ring round this place
	"note":  {"xyis", func(m *Message) bool { return at(m) && id(m) && words(*m.S, MaxText, true) }},
	"clear": {"", nil}, // lines, rings and notes away
	"ask":   {"", nil}, // may I use it?
	"give":  {"", nil}, // no longer, thanks
	// Only while the friend may use it
	"move":   {"xy", at},
	"button": {"no", func(m *Message) bool { return *m.N >= 1 && *m.N <= 3 }},
	"wheel":  {"xy", func(m *Message) bool { return small(m.X) && small(m.Y) }},
	"key": {"no+s", func(m *Message) bool {
		return *m.N >= 1 && *m.N <= MaxKey && (m.S == nil || (words(*m.S, 1, false) || *m.S == " "))
	}},
	"file":     {"isl", func(m *Message) bool { return id(m) && FileName(*m.S) && *m.Len > 0 && *m.Len <= MaxFile }},
	"file-end": {"i", id},
	"file-off": {"i", id},
	"look":     {"", nil}, // a fresh picture, please
	"bye":      {"", nil},
}

// What the one who is helped may say.
var Helped = map[string]rule{
	"hello":     {"sm", func(m *Message) bool { return Name(*m.S) && may(m.May) && m.May != "no" }},
	"may":       {"m+l", func(m *Message) bool { return may(m.May) && (m.Len == nil || (*m.Len >= 0 && *m.Len <= 600)) }},
	"paused":    {"o", nil},
	"covered":   {"r", rects},
	"size":      {"xy", func(m *Message) bool { return big(m.X) && big(m.Y) }}, // of the picture, in its own dots
	"clear":     {"", nil},
	"file-yes":  {"i", id},
	"file-no":   {"i", id},
	"file-done": {"i", id},
	"bye":       {"", nil},
}

func may(s string) bool     { return s == "see" || s == "point" || s == "use" || s == "no" }
func small(v *float64) bool { return v != nil && !math.IsNaN(*v) && math.Abs(*v) <= 100 }
func big(v *float64) bool   { return v != nil && *v >= 16 && *v <= 16384 }
func rects(m *Message) bool { return len(m.R)%4 == 0 && len(m.R) <= 4*MaxRects && units(m.R) }
func line(m *Message) bool {
	return id(m) && len(m.P) >= 2 && len(m.P)%2 == 0 && len(m.P) <= 2*MaxPoints && units(m.P)
}
func units(all []float64) bool {
	for i := range all {
		if !unit(&all[i]) {
			return false
		}
	}
	return true
}

// Parse reads a message of one side's, or says ErrBad.
func Parse(raw []byte, side map[string]rule) (*Message, error) {
	if len(raw) == 0 || len(raw) > MaxMessage || !utf8.Valid(raw) {
		return nil, ErrBad
	}
	d := json.NewDecoder(bytes.NewReader(raw))
	d.DisallowUnknownFields()
	var m Message
	if err := d.Decode(&m); err != nil {
		return nil, ErrBad
	}
	if _, err := d.Token(); err != io.EOF {
		return nil, ErrBad
	}
	if err := Check(&m, side); err != nil {
		return nil, err
	}
	return &m, nil
}

// Check holds a message against its kind's rule.
func Check(m *Message, side map[string]rule) error {
	r, ok := side[m.T]
	if !ok {
		return ErrBad
	}
	have := map[rune]bool{'x': m.X != nil, 'y': m.Y != nil, 'p': m.P != nil, 'i': m.ID != nil, 's': m.S != nil, 'n': m.N != nil,
		'o': m.On != nil, 'm': m.May != "", 'l': m.Len != nil, 'r': m.R != nil}
	must, can := map[rune]bool{}, map[rune]bool{}
	into := must
	for _, f := range r.fields {
		if f == '+' {
			into = can
			continue
		}
		into[f] = true
	}
	for f, is := range have {
		if (must[f] && !is) || (is && !must[f] && !can[f]) {
			return ErrBad
		}
	}
	if r.check != nil && !r.check(m) {
		return ErrBad
	}
	return nil
}

// Encode writes a message that Parse takes.
func Encode(m *Message, side map[string]rule) ([]byte, error) {
	if err := Check(m, side); err != nil {
		return nil, err
	}
	raw, err := json.Marshal(m)
	if err != nil || len(raw) > MaxMessage {
		return nil, ErrBad
	}
	return raw, nil
}

// Meter counts what comes in: so much a second on average, with room for a
// burst, and only so much rubbish in all.
type Meter struct {
	PerSecond, Burst float64
	Rubbish          int
	left             float64
	last             time.Time
	bad              int
}

// Take says whether n more fit now.
func (m *Meter) Take(n float64, now time.Time) bool {
	if m.last.IsZero() {
		m.left = m.Burst
	} else {
		m.left = math.Min(m.Burst, m.left+now.Sub(m.last).Seconds()*m.PerSecond)
	}
	m.last = now
	if m.left < n {
		return false
	}
	m.left -= n
	return true
}

// Bad counts a bad message; true when that's enough.
func (m *Meter) Bad() bool { m.bad++; return m.bad > m.Rubbish }
