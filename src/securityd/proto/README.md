# OpenSnitch's UI protocol

`ui.proto` is copied unchanged from OpenSnitch 1.6.9 (`proto/ui.proto` in
Debian's `opensnitch_1.6.9.orig.tar.gz`, SHA-256
9fc2fde2cb0db767d8034a2562b88851e7a6f8fb4dada8c5ea9f0514ef0edae2), by
Simone Margaritelli and the OpenSnitch contributors, licensed under the GNU
General Public License, version 3 or later. It must match the `opensnitch`
package in the image.

OpenSnitch's daemon (`opensnitchd`) is the client: it connects to the "UI"
server, which is Ferrix's security service (`ferrix-securityd`), asks it about
each new outgoing connection that no rule covers (`AskRule`), and sends it
statistics every second (`Ping`). Because `ferrix-securityd` is built from this
file, it is licensed GPL-3.0-or-later as well.
