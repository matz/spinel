# An operand is read in its turn: ahead of what a later argument or a `**`
# writes, with a block expression that acts after them.
def m(*a, k: 0, &b)
  p a, k
end
class Integer
  def n(*a, k: 0, &b) = p(self, a, k)
end
x = 1
m(x, (x = 7), &(puts(:b); nil))
x = 1
m(x, *(x = 8; [x]), &(puts(:b); nil))
x = 1
x.n((x = 9), k: x, &(puts(:b); nil))
x = 1
x.n(k: (x = 9), &(puts(:b); nil))
$g = 1
def bump = $g += 1
m($g, bump, $g, bump, k: $g, &(puts(:b); nil))
m([$g], "#{$g}", bump, **{k: bump}, &(puts(:b); nil))
x = 1
m(k: x, **(x = 2; {}), &(puts(:b); nil))
x = 1
x.n(x, **(x = 2; {k: x}), &(puts(:b); nil))
