#!/usr/bin/env perl
# Génère les visuels du menu HOME (sans dépendance : modules Perl de base).
#   assets/icon.png    48x48  (icône)
#   assets/banner.png  256x128 (bannière en haut du menu HOME)
#   assets/banner.wav  son court de la bannière (PCM 16 bits mono)
# À remplacer par de vrais visuels plus tard (garder les mêmes tailles).
use strict;
use warnings;
use Compress::Zlib;
use File::Basename;
use File::Path qw(make_path);

my $out = shift // dirname(__FILE__) . "/../assets";
make_path($out);

sub crc32_png { return Compress::Zlib::crc32($_[0]); }

sub write_png {
    my ($path, $w, $h, $px) = @_;  # $px->[y][x] = [r,g,b,a]
    my $raw = '';
    for my $y (0 .. $h - 1) {
        $raw .= "\0";
        $raw .= pack('C4', @{ $px->[$y][$_] }) for 0 .. $w - 1;
    }
    my $chunk = sub {
        my ($type, $data) = @_;
        return pack('N', length $data) . $type . $data . pack('N', crc32_png($type . $data));
    };
    open my $f, '>:raw', $path or die "$path: $!";
    print $f "\x89PNG\r\n\x1a\n";
    print $f $chunk->('IHDR', pack('NNCCCCC', $w, $h, 8, 6, 0, 0, 0));
    print $f $chunk->('IDAT', compress($raw, 9));
    print $f $chunk->('IEND', '');
    close $f;
}

sub canvas {
    my ($w, $h, $c) = @_;
    return [ map { [ map { [@$c] } 1 .. $w ] } 1 .. $h ];
}

sub rect {
    my ($px, $x, $y, $w, $h, $c) = @_;
    for my $j ($y .. $y + $h - 1) {
        next if $j < 0 || $j >= @$px;
        for my $i ($x .. $x + $w - 1) {
            next if $i < 0 || $i >= @{ $px->[0] };
            $px->[$j][$i] = [@$c];
        }
    }
}

# Dessin : une bulle ronde et trois barres de son (pas le logo d'Amazon).
my ($bg, $cy, $dk) = ([0x10,0x15,0x1C,255], [0x28,0xB5,0xD8,255], [0x06,0x22,0x2B,255]);
sub icon {
    my ($px, $cx, $cy0, $r) = @_;
    for my $y (0 .. $#$px) { for my $x (0 .. $#{ $px->[0] }) {
        $px->[$y][$x] = [@$cy] if ($x - $cx) ** 2 + ($y - $cy0) ** 2 <= $r * $r;
    } }
    my $w = int($r / 5);
    for my $b ([-2, 0.5], [0, 1.1], [2, 0.5]) {
        my $h = int($r * $b->[1]);
        rect($px, int($cx + $b->[0] * $w * 1.1 - $w / 2), int($cy0 - $h / 2), $w, $h, $dk);
    }
}
my $i = canvas(48, 48, $bg);   icon($i, 24, 24, 20);  write_png("$out/icon.png", 48, 48, $i);
my $b = canvas(256, 128, $bg); icon($b, 128, 64, 48); write_png("$out/banner.png", 256, 128, $b);
# Deux notes douces.
my ($rate, $pcm) = (22050, '');
for my $n (0 .. $rate * 0.6) {
    my $t = $n / $rate;
    my $s = sin(6.28318 * 523 * $t) * exp(-6 * $t);
    $s += sin(6.28318 * 784 * ($t - 0.15)) * exp(-6 * ($t - 0.15)) if $t > 0.15;
    $pcm .= pack('s<', int(9000 * $s));
}
open my $w, '>:raw', "$out/banner.wav" or die $!;
print $w 'RIFF', pack('V', 36 + length $pcm), 'WAVEfmt ', pack('VvvVVvv', 16, 1, 1, $rate, $rate * 2, 2, 16), 'data', pack('V', length $pcm), $pcm;
close $w;
