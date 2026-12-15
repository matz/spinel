alias $a $b
p defined?($a)
p defined?($b)
$a = 1
p defined?($a)
p defined?($b)
alias $c $d
p defined?($c)
p [$c]
$d = 2
p defined?($c), defined?($d)
alias $e $f
p [defined?($e), defined?($f)]
$f ||= 3
p [defined?($e), defined?($f), $e]
alias $g $h
p defined?($g)
$g, x = 4, 5
p [defined?($g), defined?($h), $h]
alias $i $j
def wi = ($i += 1)
p defined?($j)
$j = 10
wi
p [defined?($i), $j]
alias $k $l
p defined?($k)
begin
  raise "x"
rescue => $k
end
p [defined?($l), $l.message]
alias $m $n
p defined?($n)
for $m in [7]
end
p [defined?($n), $n]
alias $mt $&
"ab" =~ /b/
p [defined?($mt), $mt]
alias $o $stdout
p defined?($o)
