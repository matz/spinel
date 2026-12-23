# Where the value of `a.index(v) || d` meets a nil from elsewhere -- the
# right operand, or another write of the slot it lands in -- `|`, `&` and `^`
# on that nil are nil's: true and false. (infer-test runs it under
# --strict-rbs too.)
class Slot
  attr_accessor :i
end

def maybe(f) = f ? nil : 4
def early(a, v)
  return if a.empty?
  a.index(v) || -1
end
def jumps(a, v) = a.index(v) || (return nil)
def thrown(a, v) = catch(:t) { a.index(v) || throw(:t) }

a = [3, 4]
b = [7]
h = { 1 => 2 }
v = a.index(9) || b.index(9)
p(v | 1)
p((a.index(9) || h[5]) | 1)
p((a.index(9) || nil) & 1)
p((a.index(9) || (b.index(9) || h[5])) | 1)
p((a.index(9) || maybe(ARGV.empty?)) | 1)
p((a.index(4) || h[5]) | 2)
p((a.index(9) || 6) | 1)
p((a.index(9) || b.index(9) || 2) | 1)
p(early(a, 9) & 1, early([], 9) & 1)
p(jumps(a, 4) | 2, jumps(a, 9) | 1)
p(thrown(a, 4) | 2, thrown(a, 9) | 1)
s = Slot.new
p(s.i ^ 1)
s.i = a.index(9) || -1
p(s.i & 1)
x = nil
x = a.index(9) || -1 if ARGV.length > 0
p(x | 1)
hs = {}
hs["k"] = a.index(9) || -1
p(hs["k"] & 1, hs["q"] | 2)
