# The enclosure

**English** · [Français](README.fr.md)

Three parts, PLA, printed on a Bambu Lab A1.

| File | Size | Settings |
|---|---|---|
| `marelleo-corps.stl` | 120 × 120 × 80 mm | open face up, no supports |
| `marelleo-base.stl` | 120 × 120 × 29 mm | flat |
| `marelleo-molette.stl` | 24 × 24 × 12 mm | flat, 100 % infill |

0.4 mm nozzle, 0.2 mm layers, three walls, 15 % infill.

The circle engraved on the top says where to put the figurine, because the NFC
reader's antenna is right underneath. Its range goes through 3 mm of PLA
without difficulty.

**M3 brass inserts**, not self-tapping screws. Screwing into printed plastic
holds once or twice, then the material splits along the layers. The insert
goes on the hole, you come down on it with the tip of the soldering iron, the
brass heats up, melts the plastic around itself and sinks in. As it cools you
have a metal thread captured in the part.

The model was drawn in Fusion 360 on the free hobbyist licence.

## The reworks

Two OpenSCAD scripts rework the parts from the original STLs, without going
back to Fusion. Every dimension they use was measured in the mesh, or with
calipers on the produced parts. None was remembered.

**The STLs in the table above are what these scripts produce.** They are
regenerated in place:

```sh
openscad --export-format binstl -o marelleo-corps.stl corps-reprise.scad
openscad --export-format binstl -o marelleo-base.stl  base-reprise.scad
```

And the two coupons, which are not versioned because they are thrown away
after use:

```sh
openscad -D GABARIT="usb" --export-format binstl -o gabarit-usb.stl corps-reprise.scad
openscad -D GABARIT="nfc" --export-format binstl -o gabarit-nfc.stl corps-reprise.scad
```

> **Neither part has been printed in full yet.** The coupons validated the
> reader's hole spacing and the socket's cutout separately, but the complete
> body comes straight from here and has never been assembled. And the
> speaker's mounting is not reworked: that is the last open item.

**`base-reprise.scad`: the four raft holes.** They were 0.95 mm across, for
M2.5 inserts 3.5 mm in outer diameter. The insert had to displace almost all
the material it met, and that material came back up into the thread. Now
drilled at 3.2 mm, original depth kept, 6.5 mm for a 5 mm insert: the last
millimetre and a half is where the displaced material goes.

**`corps-reprise.scad`: the USB-C socket and the NFC reader's pads.**

The original USB opening is a 9 x 3.5 mm oval sized to let a plug through. A
panel socket needs a dimensioned cutout, 13.6 x 6.3 with R1.3 corners, and a
precise wall thickness, the one its groove clamps. Around the old opening the
wall had been hollowed to 1 mm, elsewhere it is 4 mm: the script fills the
pocket, brings the whole bezel area to `EPAISSEUR`, and cuts the aperture.

The aperture is 0.5 mm wider than the manufacturer's figure on each side. What
goes through it is not the socket's sides but its two retention clips, which
stick out: measured on the printed coupon.

The NFC reader's two pads, 12 x 12 x 3 mm, were solid: no pilot hole, hence
material going everywhere when an insert is melted in. They are now bored at
3.2 mm over 4 mm of depth, 3 mm of pad plus 1 mm into the ceiling, which is
where the displaced material goes.

Their spacing was corrected too. The module is 43 x 41 mm and its two screws
sit 7.5 mm from each of their two neighbouring edges, so **28 x 26 mm**
between centres. The original model assumed an 8.5 mm inset, hence 26 x 24: one
millimetre too much per side. It shows on an assembled box, where the melted
inserts sit towards the outer corners of the pads rather than at their centre.
The module's centre does not move: it is what puts the antenna under the
engraved circle.

`INSERT_L` defaults to 3, which leaves the module exactly where it is. A 5 mm
insert then stands 1 mm proud under the pad and the module rests on its rim,
which is intended: making the pads long enough to swallow it would push the
antenna away from the figurine, and read range pays for it.

`EPAISSEUR` and `INSERT_L` are the two numbers to revisit for the parts you
have. The thickness sits at 2.0 mm, and that one is measured: it is where the
socket's groove grips on the printed coupon.

## The coupons

Slices of the body, same thickness and same print orientation. Ten minutes of
PLA to find out whether a part fits, instead of ten hours of enclosure.

The NFC one carries the two pads at their spacing. It is laid flat **by a half
turn about X, not by a mirror**, and the difference cost one test print. In
the box the module screws on from below; on the coupon it is laid on from
above, so it is upside down. A half turn turns the coupon over with it and the
two match. A mirror instead produces the reflection, which the module can only
meet by pivoting: both screws go in, the spacing looks right, and the board
sits askew.
