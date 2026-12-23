#!/usr/bin/env perl
# Convertit alexa.tflite (projet micro-wake-word-models d'ESPHome, licence Apache 2.0) en source/micro/wake_model.h.
#   perl tools/make_wake_model.pl alexa.tflite > source/micro/wake_model.h
# Les numéros de tenseurs sont ceux de la version 2 du modèle.
use strict; use warnings;
local $/; open my $F, "<:raw", $ARGV[0] or die $!; my $d = <$F>;
sub u32 { unpack "V", substr $d, $_[0], 4 } sub i32 { unpack "l<", substr $d, $_[0], 4 } sub u16 { unpack "v", substr $d, $_[0], 2 }
sub fld { my ($t, $i) = @_; my $vt = $t - i32($t); my $o = 4 + 2 * $i; return 0 if $o >= u16($vt); my $x = u16($vt + $o); return $x ? $t + $x : 0 }
sub ind { my $p = shift; return $p ? $p + u32($p) : 0 }
sub fv { my ($t, $i) = @_; my $p = ind(fld($t, $i)); return $p ? ($p + 4, u32($p)) : (0, 0) }
my $m = u32(0); my ($bp) = fv($m, 4); my ($sp) = fv($m, 2); my ($tp) = fv(ind($sp), 0);
sub tensor { my $t = ind($tp + 4 * shift); my $q = ind(fld($t, 4)); my ($sc, $n) = fv($q, 2); my ($zp) = fv($q, 3);
    my ($dp, $dn) = fv(ind($bp + 4 * u32(fld($t, 2) || 0)), 0) if fld($t, 2);
    return ([map { unpack "f<", substr $d, $sc + 4 * $_, 4 } 0 .. $n - 1], i32($zp), $dp, $dn) }
print "// Généré par tools/make_wake_model.pl à partir d'alexa.tflite (Kevin Ahrendt / ESPHome, Apache 2.0). Ne pas modifier.\n#pragma once\n#include <cstdint>\nnamespace wakemodel {\n";
my @L = (['conv0',31,30,42,44],['dw1',29,28,46,48],['pw1',27,26,48,49],['dw2',25,24,51,53],['pw2',23,22,53,54],['dw3',21,20,56,58],['pw3',19,18,58,59],['dw4',17,16,60,62],['pw4',15,14,62,63],['fc',13,12,66,67]);
for my $l (@L) { my ($n, $w, $b, $in, $out) = @$l;
    my ($ws, undef, $wp, $wn) = tensor($w); my (undef, undef, $bp2, $bn) = tensor($b); my ($is, $iz) = tensor($in); my ($os, $oz) = tensor($out);
    print "static const int8_t ${n}_w[$wn] = {", join(',', unpack 'c*', substr $d, $wp, $wn), "};\n";
    print "static const int32_t ${n}_b[", $bn / 4, "] = {", join(',', unpack 'l<*', substr $d, $bp2, $bn), "};\n";
    print "static const float ${n}_m[", scalar(@$ws), "] = {", join(',', map { sprintf '%.9ef', $_ * $is->[0] / $os->[0] } @$ws), "};\n";
    print "constexpr int ${n}_iz = $iz, ${n}_oz = $oz;\n"; printf "constexpr float fc_scale = %.9ef;\n", $os->[0] if $n eq 'fc'; }
print "}\n";
