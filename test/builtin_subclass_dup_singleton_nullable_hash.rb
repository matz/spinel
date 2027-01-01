# spinel: share
# Regression coverage for nullable TY_POLY_POLY_HASH guards emitted by
# user_dispatch_arg (97 bytes even with a 1-char variable name).
class Table < Hash
  def check(o) = self != o
end
h = Table.new
def h.!=(o = nil) = o ? :sg_ne : :nil_ne
arg = { "a" => 1, 2 => "b" }
p [h.check(arg), h != arg, h.check(nil), h != nil]

class Box
  attr_reader :sz
  def []=(k = nil, v = 0)
    @sz = k ? k.size : -1
  end
end
x = Box.new
x[arg] = 1
b = [x, 1].first
b[arg] = 2
p x.sz
b[nil] = 3
p x.sz
