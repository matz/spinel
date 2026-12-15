# An alias of a global that is itself an alias names the global the old
# name stands for where the alias is made, as in CRuby
$b1 = 1
alias $a1 $b1
alias $c1 $a1
p $c1, $a1
$c1 = 5
p $b1, $a1
alias $d1 $c1
$d1 += 1
p $b1, $c1
# an alias made before its old name is aliased keeps that old name's own
alias $c2 $a2
alias $a2 $b2
$b2 = :b
$a2 = :a
p $c2, $a2, $b2
$c2 = :c
p $b2
# the two names of one global, aliased back the other way
alias $x3 $y3
alias $y3 $x3
$y3 = 9
p $x3, $y3
