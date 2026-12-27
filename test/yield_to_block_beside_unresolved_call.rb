# A Regexp or an Array a method yields reaches the block of a call on a boxed
# receiver, beside other calls of the name with a block.
module Kernel
  def zork(r) = yield(r)
end

class P2; end

VS = [(1..3), [], 0, P2.new, 3]
$r = []

def go(x)
  x.zork(/a/) { |z| $r << z; next 3 }
end

v = [3, "s"][ARGV.size]
v.zork(/b/) { |z| p z, z.class }
v.zork([1]) { |z| p z, z.class }
VS[3].zork(/a/) { |z| $r << z }
VS[3].zork(/c/) { $r << :n }
p $r
