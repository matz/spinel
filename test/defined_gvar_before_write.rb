# defined?($g) of a program global is nil until a write of it has run:
# a plain write, an op-write, ||=, a multiple assignment target (also
# a splat one), a rescue => $g, a for $g, and a write in a method,
# a block, a thread or an expression
p defined?($g)
def show = defined?($g)
p show
$g = 1 if ARGV.size > 5
p defined?($g), show
$g = 2
p defined?($g), show
p defined?($never)
$h = nil
p defined?($h)
p defined?($stdout), defined?($0), defined?($~), defined?($1), defined?($;)
"ab" =~ /(a)/
p defined?($~), defined?($1), defined?($2), defined?($&)
$m1, ($m2, $m3) = 1, [2, 3]
p defined?($m1), defined?($m3)
p defined?($o)
$o ||= nil
p defined?($o)
p defined?($a2)
$a2 &&= 5
p defined?($a2)
begin
  $r = raise("x")
rescue
end
p defined?($r)
x = ($e = 7) + 1
p x, defined?($e)
p defined?($c1), defined?($c2), defined?($c3), defined?($c4), defined?($c5)
[1].each { $c1 = _1 }
p defined?($c1)
i = 0
while ($c2 = i) < 1
  i += 1
end
p defined?($c2)
puts "s#{$c3 = 3}"
p defined?($c3)
$cx, *$c4 = 1, 2, 3
p defined?($c4), $c4
v = ($c5 ||= 9)
p v, defined?($c5)
t = Thread.new { $c6 = 1 }
p defined?($c6) if false
t.join
p defined?($c6)
r = case 1 when 1 then $c7 = :c end
p r, defined?($c7)
$c8 = (Integer("x") rescue p(defined?($c8)))
p defined?($c8)
def mc(a) = ($c9 = a)
p defined?($c9)
p mc(4), defined?($c9)
begin; $c10 += 1; rescue; p [:e, defined?($c10)]; end
p defined?($c10)
$c11 = [1, 2]
$c11[0] = 5
p defined?($c11)
p defined?($r1)
begin
  raise "x"
rescue => $r1
end
p defined?($r1)
for $f1 in [1] do end
p defined?($f1)
$r2 = 1 if ARGV.size > 3
begin; raise "y"; rescue => $r2; end
p defined?($r2)
p defined?($VERBOSE), defined?($DEBUG), defined?($FILENAME), defined?($stdout), defined?($LOAD_PATH)
$VERBOSE = $VERBOSE
$stdout = $stdout
p defined?($VERBOSE), defined?($stdout)
