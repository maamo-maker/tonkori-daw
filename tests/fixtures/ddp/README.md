# DDP golden fixtures

Copied from the ddp-reverse-eng project (MIT licence, see `LICENSE`): each folder holds a cue sheet,
`run.args` (`FRAMES [options]`: `-t` CD-Text, `-c` IMAGE.cue, `-m ID` master ID) and the fileset
that cue2ddp (ddptools 1.1) wrote for it. The audio is the position pattern of `bin/mkwav`
(stereo sample i holds L = i & 0xffff, R = i >> 16), so only its checksums are kept.

`035-upc-12-digits` and `091-cdtext-extended` take their expected output from `093-ref-catalog-ean`
and `092-ref-cdtext-extended`: cue2ddp refuses or ignores those inputs, and the reference writer's
documented behaviour (EAN from a 12-digit UPC-A; COMPOSER, ARRANGER and MESSAGE as CD-Text) is checked instead.

Self-test group [31] rebuilds every fileset with Tonkori's DDP writer and compares DDPID, DDPMS,
SD, CDTEXT.BIN, IMAGE.cue byte for byte, and the MD5 and CRC-32 of IMAGE.DAT.
