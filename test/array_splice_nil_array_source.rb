# A slice's []= given an Array that is nil (`a[7..]` past the end) stores one
# nil element in the place of the slice, and what reads the elements after it,
# a block's parameter too, reads nil.
def ints
  a = [1, 2, 3]
  n = a[7..]
  a[0, 1] = n
  x = a[0]
  p x
  p a.first
  a.each { |v| p v }
  p a.map { |v| v.nil? }
  p(a[0] == nil)
  p a[1] + 1
  begin
    p a.sum
  rescue TypeError => e
    puts e.message
  end
  p a.compact
  p a
end
ints

def floats
  a = [1.5, 2.5, 3.5]
  a[0..1] = a[7..]
  p a[0]
  a.each { |v| p v }
  p a
end
floats

def strings
  a = %w[a b]
  r = (a[0, 1] = a[7..])
  p r
  p a[0]
  a.each { |v| p v }
  p a.map { |v| v.to_s }
end
strings

def kept
  a = [1, 2, 3]
  a[0, 1] = a[1..]
  p a
  a[1, 2] = a[0, 1]
  p a
  a[1..1] = a.first(0)
  p a
end
kept

def rows(k)
  a = [[1, 2], [3], [4]]
  a[0, 1] = a[k..]
  p a
  m = [1, "b", :c]
  m[1..] = m[k..]
  p m
end
rows(1)
rows(9)

class Holder
  attr_accessor :list
  def initialize
    @list = [4, 5, 6]
  end

  def tail(k)
    return nil if k > 8
    @list[k, 1]
  end

  def cut(k)
    @list[1, 1] = tail(k)
    @list.each { |v| p v }
  end
end
Holder.new.cut(2)
Holder.new.cut(5)
Holder.new.cut(9)
h = Holder.new
h.list[0, 2] = h.list[8..]
p h.list[0]
p h.list
h.list.each { |v| p v }

def negative_length(n)
  a = [1, 2]
  a[0, 1] = a[0, n]
  a.each { |v| p v }
end
negative_length(-1)
negative_length(0)

# a source with no write to follow: a parameter, a block parameter, a global, a constant, a reader
def nil_from_param(src)
  a = [1, 2]
  a[0, 1] = src
  a.each { |x| p x }
end
nil_from_param([3, 4][9..])
nil_from_param([7])
$nil_slice = [3, 4][9..]
NIL_SLICE = [3, 4][9..]
NilHolder = Struct.new(:src)
def nil_to_block = yield([3, 4][9..])
nil_to_block { |src| a = [1, 2]; a[0, 1] = src; a.each { |x| p x } }
g = [1, 2]; g[0, 1] = $nil_slice; g.each { |x| p x }
k = [1, 2]; k[0, 1] = NIL_SLICE; k.each { |x| p x }
h = [1, 2]; h[0, 1] = NilHolder.new([3][9..]).src; h.each { |x| p x }

# the receiver is a call's value, held while the nil array is made
def nil_splice_recv = [2, 3]
none = [1][9..]
2000.times { nil_splice_recv[0, 1] = none }
p nil_splice_recv[0, 1] = none
