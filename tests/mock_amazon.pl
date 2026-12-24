#!/usr/bin/env perl
# Faux serveur Amazon : http://127.0.0.1:9999/<hôte réel>/<chemin>. Vérifie les requêtes et note tout dans le journal.
use strict; use warnings; use IO::Socket::INET; use JSON::PP; use Encode; use Digest::SHA qw(sha256_base64); use POSIX qw(strftime);
$| = 1;
my $srv = IO::Socket::INET->new(LocalAddr => '127.0.0.1', LocalPort => 9999, Listen => 5, ReuseAddr => 1) or die $!;
my ($posts, $hist, $challenge) = (0, 0, $ENV{CHALLENGE_FILE});
my ($evText, $down) = (0, "$challenge.down"); my $caps = 0; my $rich = 0; my $recog = 0; my $serial;
$SIG{CHLD} = "IGNORE";
sub speak { my ($b, $cap) = @_; my $n = "\r\n";
    my $pl = $cap ? qq(,"caption":{"type":"WEBVTT","content":"WEBVTT\\n\\n1\\n00:00.000 --> 00:02.000\\n$cap"}) : "";
    return "--$b${n}Content-Type: application/json; charset=UTF-8$n$n" . qq({"directive":{"header":{"namespace":"SpeechSynthesizer","name":"Speak"},"payload":{"url":"cid:son_1","format":"AUDIO_MPEG","token":"t"$pl}}})
        . "$n--$b${n}Content-Type: application/octet-stream${n}Content-ID: <son_1>$n${n}MP3\r\n\0DATA$n--$b"; }
my $lastText = ''; my $sentAt = 0;
while (my $c = $srv->accept) {
    my ($line, %h) = (scalar <$c>);
    next unless $line;
    while (my $l = <$c>) { $l =~ s/\r?\n$//; last if $l eq ''; my ($k, $v) = split /:\s*/, $l, 2; $h{lc $k} = $v; }
    my $body = ''; read($c, $body, $h{'content-length'}) if $h{'content-length'};
    my ($m, $p) = split / /, $line;
    my ($st, $out, $x) = (200, '{}', '');
    my $bad = sub { print "ECHEC: $_[0]\n"; $st = 400; };
    if ($p =~ m{/v20160207/directives$}) {   # canal descendant : reste ouvert, dans un autre processus
        if ($p =~ m{bob-dispatch}) { print $c "HTTP/1.1 403 X\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"; close $c; print "GET $p -> 403\n"; next; }
        print "GET $p -> 200\n";
        kill "TERM", $ENV{OLD} if $ENV{OLD};   # un seul canal à la fois
        if (!($ENV{OLD} = fork)) { close $srv; $c->autoflush(1); print $c "HTTP/1.1 200 OK\r\nDate: ", strftime("%a, %d %b %Y %H:%M:%S GMT", gmtime), "\r\nContent-Type: multipart/related; boundary=----bas; type=x\r\nConnection: close\r\n\r\n";
            for (1 .. 200) { select undef, undef, undef, 0.1; if (-e "$down.late") { unlink "$down.late"; select undef, undef, undef, 2; print $c "\r\nContent-Type: application/json\r\n\r\n{\"directive\":{\"header\":{\"namespace\":\"Alerts\",\"name\":\"SetAlert\"},\"payload\":{\"token\":\"tardif\",\"type\":\"TIMER\",\"scheduledTime\":\"" . strftime("%Y-%m-%dT%H:%M:%S.000Z", gmtime(time + 60)) . "\"}}}\r\n------bas"; }
                if (-e "$down.app") { unlink "$down.app"; my $np = encode_json({command => "NotifyNowPlayingUpdated", payload => encode_json({update => {update => {nowPlayingData => {infoText => {title => "Titre", subText1 => "Chanteur", subText2 => "Album"}, mainArt => {largeUrl => "https://i/a.jpg"}, progress => {mediaLength => 199773}}}}})}); my $nc = encode_json({command => "PUSH_NOTIFICATION_CHANGE", payload => "{}"});
                    print $c "\r\nContent-Type: application/json\r\n\r\n" . encode_json({directive => {header => {namespace => "Alexa.X", name => "Y"}, payload => {renderingUpdates => [{resourceMetadata => $np}, {resourceMetadata => $nc}]}}}) . "\r\n------bas"; }
                if (-e $down) { unlink $down; my $j = sub { "\r\nContent-Type: application/json\r\n\r\n{\"directive\":{\"header\":{\"namespace\":\"$_[0]\",\"name\":\"$_[1]\"},\"payload\":{$_[2]}}}\r\n------bas" };
                print $c speak("----bas", "Deuxième réponse."), $j->("Alerts", "SetAlert", "\"token\":\"al1\",\"type\":\"TIMER\",\"scheduledTime\":\"" . strftime("%Y-%m-%dT%H:%M:%S+0000", gmtime(time + 300)) . "\""), $j->("SpeechRecognizer", "ExpectSpeech", "\"timeoutInMilliseconds\":8000,\"initiator\":{\"type\":\"SUITE\",\"payload\":{\"token\":\"fil1\"}}"), $j->("TemplateRuntime", "RenderTemplate", q("token":"c","type":"WeatherTemplate","title":{"mainTitle":"Lyon","subTitle":"mercredi"},"currentWeather":"6°","description":"Averses","highTemperature":{"value":"9°"},"lowTemperature":{"value":3},"currentWeatherIcon":{"sources":[{"url":"https://i/petit.png","widthPixels":88},{"url":"https://i/grand.png","darkBackgroundUrl":"https://i/sombre.png","widthPixels":512},{"url":"https://i/geant.png","widthPixels":1200}]},"weatherForecast":[{"day":"Jeu","highTemperature":"9°","lowTemperature":"3°","image":{"sources":[{"url":"https://i/j.png"}]}}])),
                    $j->("TemplateRuntime", "RenderPlayerInfo", q("audioItemId":"a","content":{"title":"Morceau","titleSubtext1":"Artiste","titleSubtext2":"Album","mediaLengthInMilliseconds":200000,"art":{"sources":[{"url":"https://i/p.jpg","size":"LARGE"}]},"provider":{"name":"TuneIn"}})),
                    $j->("AudioPlayer", "Play", q("playBehavior":"REPLACE_ALL","audioItem":{"audioItemId":"a","stream":{"url":"https://flux/1.mp3","streamFormat":"AUDIO_MPEG","offsetInMilliseconds":1500,"token":"jeton1"}})),
                    $j->("AudioPlayer", "Play", q("playBehavior":"ENQUEUE","audioItem":{"audioItemId":"b","stream":{"url":"cid:son_1","token":"jeton2"}})), $j->("Speaker", "AdjustVolume", "\"volume\":-25"); } }
            exit 0; }
        close $c; next;
    }
    if ($p eq '/api.amazon.com/auth/register') {
        my $j = decode_json($body); my $a = $j->{auth_data}; $serial = $j->{registration_data}{device_serial};
        open my $f, '<', $challenge; my $want = <$f>; (my $got = sha256_base64($a->{code_verifier})) =~ tr{+/}{-_};
        $bad->("PKCE $got / $want") if $got ne $want;
        $bad->('code') if $a->{authorization_code} ne 'ANcode+/=1';
        $bad->('client_id') if pack('H*', $a->{client_id}) !~ /^[0-9A-F]{32}#A2IVLV5VM2W81$/;
        $bad->('cookies') if ref $j->{cookies}{website_cookies} ne 'ARRAY' or ref $j->{user_context_map} ne 'HASH';
        $out = $st == 200 ? '{"response":{"success":{"tokens":{"bearer":{"access_token":"a","refresh_token":"Atnr|re+fresh"},"website_cookies":[{"Name":"session-id","Value":"com1"}]}}}}' : '{"response":{"error":{"code":"InvalidValue"}}}';
    } elsif ($p =~ m{^/alexa.amazon.com/api/users/me}) {
        $bad->('cookie me') if ($h{cookie} // '') !~ /session-id=com1/;
        $out = '{"marketPlaceDomainName":"www.amazon.fr"}';
    } elsif ($p eq '/www.amazon.fr/ap/exchangetoken/cookies') {
        $bad->('token') if $body !~ /source_token=Atnr%7Cre%2Bfresh&/ or $body !~ /domain=\.amazon\.fr&/;
        $out = '{"response":{"tokens":{"cookies":{".amazon.fr":[{"Name":"session-id","Value":"fr1"},{"Name":"at-acbfr","Value":"\"x|y\""}]}}}}';
    } elsif ($p =~ m{^/alexa.amazon.fr/api/devices-v2}) { $st = 404;
    } elsif ($p eq '/alexa.amazon.fr/api/language') { $st = 404;   # force l'essai de l'adresse suivante
    } elsif ($p eq '/alexa.amazon.fr/spa/index.html') { $x = "Set-Cookie: csrf=-12345; Domain=.amazon.fr; Path=/\r\n"; $out = '<html>';
    } elsif ($p =~ m{/api/endpoints$}) { $out = '{"websiteApiUrl":"https://eu-api-alexa.amazon.fr"}';
    } elsif ($p =~ m{^/eu-api-alexa.amazon.fr/api/devices-v2}) {
        $bad->('csrf') if ($h{csrf} // '') ne '-12345' or $h{cookie} !~ /at-acbfr="x\|y"/;
        $out = '{"devices":[{"accountName":"Téléphone","serialNumber":"P1","deviceType":"T0","deviceOwnerCustomerId":"C","deviceFamily":"VOX","online":true,"capabilities":[]},{"accountName":"Echo Salon","serialNumber":"G0911","deviceType":"T1","deviceOwnerCustomerId":"C","deviceFamily":"ECHO","online":true,"capabilities":["AUDIO_PLAYER"]}]}';
    } elsif ($p eq '/eu-api-alexa.amazon.fr/api/behaviors/preview') {
        if ($posts++ == 0) { $st = 401; $out = ''; }               # cookies périmés : le client doit se reconnecter
        else {
            my $r = decode_json($body); if ($r->{sequenceJson} !~ /TextCommand/) { print "routine $r->{behaviorId} $r->{sequenceJson}\n"; $out = ""; } else { my $s = decode_json(Encode::encode_utf8($r->{sequenceJson})); my $n = $s->{startNode};
            $bad->('sequence') if $n->{type} ne 'Alexa.TextCommand' or $n->{operationPayload}{deviceSerialNumber} ne 'G0911' or $r->{behaviorId} ne 'PREVIEW';
            $lastText = Encode::encode_utf8($n->{operationPayload}{text}); print "commande: $lastText\n"; $sentAt = time; $out = ''; }
        }
    } elsif ($p =~ m{^/www.amazon.fr/alexa-privacy/apd/activity}) { $out = '<meta name="csrf-token" content="tok/1="/>';
    } elsif ($p =~ m{/api/np/player}) { open my $l, ">", "$down.app"; $out = q({"playerInfo":{"infoText":{"title":"T2","subText1":"A2"},"mainArt":{"url":"https://i/b.jpg"},"progress":{"mediaLength":200}}});
    } elsif ($p =~ m{/nexus/v1/graphql}) { $bad->("graphql") if decode_json($body)->{query} !~ /endpoints/;
        $out = q({"data":{"endpoints":{"items":[{"friendlyName":"Capteur","displayCategories":{"primary":{"value":"TEMPERATURE_SENSOR"}},"legacyAppliance":{"applianceId":"A2","entityId":"E2","actions":[],"applianceNetworkState":{"reachability":"REACHABLE"}}},{"friendlyName":"Lampe salon","displayCategories":{"primary":{"value":"LIGHT"}},"legacyAppliance":{"applianceId":"A1","entityId":"E1","actions":["turnOn","turnOff","setBrightness"],"applianceNetworkState":{"reachability":"REACHABLE"}}},{"friendlyName":"Mon appli","legacyAppliance":{"applianceId":"A3","entityId":"E3"},"legacyIdentifiers":{"dmsIdentifier":{"deviceType":{"value":{"text":"A2IVLV5VM2W81"}}}}}]}}});
    } elsif ($p =~ m{/api/phoenix/state}) { my $q = decode_json($body);
        if ($m eq "PUT") { my $c = $q->{controlRequests}[0]; print "maison $c->{entityId} $c->{parameters}{action} ", $c->{parameters}{brightness} // $c->{parameters}{colorName} // $c->{parameters}{"targetTemperature.value"} // "", "\n"; $out = $c->{entityId} eq "E1" ? q({"controlResponses":[],"errors":[]}) : q({"errors":[{"code":"ENDPOINT_UNREACHABLE"}]}); }
        else { $bad->("etat") if @{ $q->{stateRequests} } != 2; $out = encode_json({deviceStates => [{entity => {entityId => "A1"}, capabilityStates => [encode_json({name => "powerState", value => "ON"}), encode_json({name => "brightness", value => 40})]}, {entity => {entityId => "A2"}, capabilityStates => [encode_json({name => "temperature", value => {value => 21.5, scale => "CELSIUS"}})]}]}); }
    } elsif ($p =~ m{alexashoppinglists/api/v2/lists/fetch}) { $out = q({"listInfoList":[{"listId":"L/1=","listType":"SHOP","aggregatedAttributes":{"totalActiveItemsCount":"{\"count\":3}"}}]});
    } elsif ($p =~ m{lists/L%2F1%3D/items}) { print "liste $m $body\n"; $out = $p =~ m{fetch} ? q({"itemInfoList":[{"itemId":"i1","itemName":"Lait","version":4,"itemStatus":"COMPLETE"},{"itemId":"i2","itemName":"Œufs","version":"7","itemStatus":"ACTIVE"}]}) : "{}"; $bad->("version") if $m eq "PUT" and $p !~ /i2\?version=7$/;
    } elsif ($p =~ m{behaviors/v2/automations}) { $out = q([{"automationId":"R1","name":"Bonne nuit","triggers":[{"payload":{"utterance":"bonne nuit"}}],"sequence":{"startNode":{"operationPayload":{"deviceSerialNumber":"ALEXA_CURRENT_DSN","customerId":"ALEXA_CUSTOMER_ID"}}}}]);
    } elsif ($p =~ m{your-skills-page}) { $out = q([{"block":"x"},{"block":"data","contents":[{"id":"skillsPageData","contents":{"products":[{"title":"Zen","productMetadata":{"skillId":"s2"}},{"title":"Akinator","productMetadata":{"skillId":"s1","asin":"B000000001"}}]}}]}]);
    } elsif ($p =~ m{^/eu-api-alexa.amazon.fr/api/users/me}) { $out = q({"fullName":"Camille Martin"});
    } elsif ($p =~ m{/api/bootstrap}) { $out = $ENV{NO_BOOT} ? "" : q({"authentication":{"authenticated":true,"canAccessPrimeMusicContent":true}}); $st = 404 if $ENV{NO_BOOT};
    } elsif ($p =~ m{/gp/css/homepage}) { $out = "<div id=nav-logo class=nav-prime-1><a id=nav-item-signout>";
    } elsif ($p =~ m{/api/notifications}) {
        my $ser = $serial // ""; $out = qq({"notifications":[{"id":"n1","type":"Timer","status":"ON","remainingTime":240000,"deviceSerialNumber":"$ser"},{"id":"n2","type":"Timer","status":"OFF","remainingTime":0,"deviceSerialNumber":"$ser"},{"id":"n3","type":"Alarm","status":"ON","alarmTime":1,"deviceSerialNumber":"autre"}]});
    } elsif ($p =~ m{customer-history-records-v2}) {
        $bad->('anti-csrf') if ($h{'anti-csrftoken-a2z'} // '') ne 'tok/1=';
        my $old = '{"recordKey":"C#1#T1#G0911","timestamp":' . (($sentAt - 60) * 1000) . ',"voiceHistoryRecordItems":[{"recordItemType":"ALEXA_RESPONSE","transcriptText":"VIEILLE"}]}';
        my $new = '{"recordKey":"C#2#T1#G0911","timestamp":' . ($sentAt * 1000 + 800) . ',"voiceHistoryRecordItems":[{"recordItemType":"CUSTOMER_TRANSCRIPT","transcriptText":"' . $lastText . '"},{"recordItemType":"ALEXA_RESPONSE","transcriptText":"Il est midi."}]}';
        $out = '{"customerHistoryRecords":[' . ($hist++ ? "$new,$old" : $old) . ']}';
    } elsif ($p =~ m{audio/transcriptions}) {
        $bad->('audio') if $body !~ /RIFF/ or $body !~ /name="model"/ or $h{authorization} ne 'Bearer cle123';
        $out = '{"text":" Alexa, Éteins la lumière. "}';
    } elsif ($p =~ m{^/api.amazon.\w+/auth/token$}) {
        $bad->("jeton") if $body !~ /source_token=Atnr%7Cre%2Bfresh&/;
        $out = q({"access_token":"Atza|acces","token_type":"bearer","expires_in":3600});
    } elsif ($p eq "/api.amazonalexa.com/v1/devices/\@self/capabilities") {
        $bad->("capacites") if $m ne "PUT" or !decode_json($body)->{capabilities};
        if ($body =~ /TemplateRuntime/ and !$rich++) { $st = 400; $out = q({"message":"refus de test"}); } else { $caps++; $st = 204 if $st == 200; $out = ""; }
    } elsif ($p =~ m{/v20160207/events$}) {
        $bad->("jeton avs") if $h{authorization} ne "Bearer Atza|acces" or !$caps;
        my ($js) = $body =~ /charset=UTF-8\r\n\r\n(.*?)\r\n--Alexa3dsLimite/s; my $e = decode_json($js); my $hd = $e->{event}{header};
        $bad->("contexte") if @{ $e->{context} } != 4 or !$hd->{messageId};
        print "evenement $hd->{namespace}.$hd->{name}\n"; $out = "";
        if ($hd->{namespace} eq "Text") { $st = 400; $out = q({"header":{"namespace":"System","name":"Exception"},"payload":{"code":"INVALID_REQUEST_EXCEPTION","description":"x"}}); }
        elsif ($hd->{name} eq "TextMessage" and ($e->{event}{payload}{text} // "") eq "stop") { $x = "Content-Type: multipart/related; boundary=haut\r\n"; $out = "--haut\r\nContent-Type: application/json\r\n\r\n" . q({"directive":{"header":{"namespace":"InteractionModel","name":"RequestProcessingCompleted"},"payload":{}}}) . "\r\n--haut--\r\n"; }
        elsif ($hd->{name} eq "TextMessage") { $bad->("texte") if $e->{event}{payload}{text} ne decode("UTF-8", "éteins la lumière"); $x = "Content-Type: multipart/related; boundary=haut; type=x\r\n"; $out = speak("haut", "Il est midi.") . "--\r\n"; if ($evText++) { open my $l, ">", "$down.late"; } }
        elsif ($hd->{name} eq "PlaybackNearlyFinished") { my ($ps) = grep { $_->{header}{namespace} eq "AudioPlayer" } @{ $e->{context} };
            $bad->("etat lecteur") if $e->{event}{payload}{token} ne "jeton1" or $ps->{payload}{playerActivity} ne "PLAYING" or $ps->{payload}{offsetInMilliseconds} != 4200;
            $x = "Content-Type: multipart/related; boundary=haut\r\n"; $out = "--haut\r\nContent-Type: application/json\r\n\r\n" . q({"directive":{"header":{"namespace":"AudioPlayer","name":"Play"},"payload":{"playBehavior":"REPLACE_ENQUEUED","audioItem":{"stream":{"url":"https://flux/3.mp3","token":"jeton3"}}}}}) . "\r\n--haut--\r\n"; }
        elsif ($hd->{name} eq "Recognize") { my $who = $e->{event}{payload}{initiator}; $bad->("initiator") if $recog++ == 2 ? ($who->{type} ne "SUITE" or $who->{payload}{token} ne "fil1") : $who->{type} ne "PRESS_AND_HOLD"; $bad->("son") if $body !~ /name="audio"\r\nContent-Type: application.octet-stream\r\n\r\nPCM0123\r\n/; $st = 204; open my $f, ">", $down; }
        else { $st = 204; }
    } else { $bad->("inconnu $m $p"); $st = 404; }
    print "$m $p -> $st\n";
    print $c "HTTP/1.1 $st X\r\nDate: ", strftime('%a, %d %b %Y %H:%M:%S GMT', gmtime), "\r\n${x}Content-Length: ", length $out, "\r\nConnection: close\r\n\r\n$out";
    close $c;
}
