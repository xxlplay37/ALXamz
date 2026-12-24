#!/usr/bin/env perl
# Crée pc/icon.ico (16 à 256 px) : une bulle ronde et trois barres de son. Aucun logo d'Amazon.
use strict; use warnings; use Compress::Zlib; use File::Basename;
my @img;
for my $n (16, 24, 32, 48, 64, 128, 256) {
    my $raw = '';
    for my $y (0 .. $n - 1) { $raw .= "\0"; for my $x (0 .. $n - 1) {
        my ($r, $g, $b, $a) = (0, 0, 0, 0);
        for my $s (0 .. 15) {   # 16 mesures par pixel : bords lisses
            my ($u, $v) = (($x + ($s % 4 + .5) / 4) / $n * 2 - 1, ($y + (int($s / 4) + .5) / 4) / $n * 2 - 1);
            next if $u * $u + $v * $v > 0.94;
            my $bar = 0;
            for my $k ([-0.42, 0.24], [0, 0.5], [0.42, 0.24]) { my ($dx, $h, $w) = (abs($u - $k->[0]), $k->[1], 0.1);
                my $dy = abs($v) - ($h - $w); $dy = 0 if $dy < 0; $bar = 1 if $dx * $dx + $dy * $dy < $w * $w; }
            my @c = $bar ? (0x06, 0x22, 0x2B) : (0x2F, 0xC4, 0xEA); $r += $c[0]; $g += $c[1]; $b += $c[2]; $a++;
        }
        $raw .= $a ? pack('C4', $r / $a, $g / $a, $b / $a, $a * 255 / 16) : "\0\0\0\0"; } }
    my $chunk = sub { my ($t, $d) = @_; pack('N', length $d) . $t . $d . pack('N', Compress::Zlib::crc32($t . $d)) };
    push @img, [$n, "\x89PNG\r\n\x1a\n" . $chunk->('IHDR', pack('NNCCCCC', $n, $n, 8, 6, 0, 0, 0)) . $chunk->('IDAT', compress($raw, 9)) . $chunk->('IEND', '')];
}
open my $f, '>:raw', dirname(__FILE__) . '/../pc/icon.ico' or die $!;
print $f pack('vvv', 0, 1, scalar @img); my $at = 6 + 16 * @img;
for (@img) { print $f pack('CCCCvvVV', $_->[0] % 256, $_->[0] % 256, 0, 0, 1, 32, length $_->[1], $at); $at += length $_->[1]; }
print $f $_->[1] for @img;
