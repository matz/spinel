# select and filter are Struct's own: with a proc handed on as the block they read the members, not the each the
# program writes, on a receiver only the run knows.
def b(x) = [x, 1][0]
class W < Struct.new(:a, :b)
  def each = (yield 7; yield 8; yield 9; self)
end
w = W.new(1, 2)
odd = :odd?.to_proc
p b(w).select(&odd)
p b(w).filter(&odd)
