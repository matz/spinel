# spinel: gc-stress
# $~[key] by a group's name where the key allocates as it runs, `$~[(s.dup;
# "x")]`: the MatchData read first stays live while the key is built.
"Hello World" =~ /(?<x>W.)/
p $~[("x".dup; "x")]
p $~[(:x.to_s.dup; :x)]
p(($~[("x".dup; "y")] rescue $!.class))
