# A Method of a name a builtin has, captured on a receiver of either kind, called
# with `*a, **k, &b`: its wrapper's call is split on the keywords, the
# operands held in locals of the wrapper
class Box
  def select(*a, **k, &b) = [:box, a, k, b ? b.call : nil]
end
def pick(r, *a, **k, &b)
  m = r.method(:select)
  m.call(*a, **k, &b)
end
p pick(Box.new, 1, x: 2)
p pick(Box.new, 1)
p pick([1, 2, 3]) { |v| v > 1 }
p pick(Box.new, 3, y: 4) { :blk }
