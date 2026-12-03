# each_slice's block through a method_missing that hands its arguments and
# its block on with __send__, beside an each_with_index through the same
# hook. Where the hook is inlined, the slice parameter is renamed, and under
# --int-overflow=promote its slot is boxed: the slice is the Array the block
# reads, not one stored raw into that slot.
class W
  def initialize(a) = @a = a
  def method_missing(n, *args, &b) = @a.__send__(n, *args, &b)
  def respond_to_missing?(n, p = false) = @a.respond_to?(n, p)
end

w = W.new([1, 2, 3])
p w.each_slice(2).map { |s| s.sum }
out = []
w.each_with_index { |x, i| out << x * 10 + i }
p out
sums = []
w.each_slice(2) { |s| sums << s.sum }
p sums
p w.each_cons(2).map { |s| s.sum }
