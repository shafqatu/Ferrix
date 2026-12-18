// SPDX-License-Identifier: GPL-3.0-or-later

//go:build js && wasm

// The help page's share of the proof (website/help/): the very code the
// desktop uses (../proof), turned into WebAssembly, so that the page proves the
// code the same way and nothing in between can listen in. It does nothing else:
// the page's own script talks to the meeting point and to the browser's WebRTC.
//
//	const p = ferrixProof("42-teapot-lantern-anchor")
//	p.side, p.start                      the side's name; the "pake" message (hex)
//	p.finish(hex)                        → false: not a proof at all
//	p.seal("version", text)              → hex
//	p.open(side, "version", hex)         → text, or null: a wrong code
//	p.forget()
package main

import (
	"encoding/hex"
	"syscall/js"

	"ferrix.local/friend/proof"
)

func main() {
	js.Global().Set("ferrixProofApp", proof.AppID)
	js.Global().Set("ferrixProof", js.FuncOf(func(_ js.Value, args []js.Value) any {
		if len(args) != 1 || args[0].Type() != js.TypeString {
			return nil
		}
		e := proof.New(args[0].String(), proof.NewSide())
		f := func(want int, do func(a []string) any) js.Func {
			return js.FuncOf(func(_ js.Value, args []js.Value) any {
				if len(args) != want {
					return nil
				}
				a := make([]string, want)
				for i, v := range args {
					if v.Type() != js.TypeString {
						return nil
					}
					a[i] = v.String()
				}
				return do(a)
			})
		}
		return map[string]any{
			"side":  e.Side(),
			"start": hex.EncodeToString(e.Start()),
			"finish": f(1, func(a []string) any {
				b, err := hex.DecodeString(a[0])
				return err == nil && e.Finish(b) == nil
			}),
			"seal": f(2, func(a []string) any {
				b, err := e.Seal(a[0], []byte(a[1]))
				if err != nil {
					return nil
				}
				return hex.EncodeToString(b)
			}),
			"open": f(3, func(a []string) any {
				b, err := hex.DecodeString(a[2])
				if err != nil {
					return nil
				}
				plain, err := e.Open(a[0], a[1], b)
				if err != nil {
					return nil
				}
				return string(plain)
			}),
			"forget": f(0, func([]string) any { e.Forget(); return nil }),
		}
	}))
	select {}
}
