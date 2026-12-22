# A parenthesized sequence answers its last statement. When that is a call
# that never returns or answers nothing, the sequence has no value either:
# passed to a block, held for tap, or left as a block's value beside a
# `next`, it is run for its effect.
def bottom = raise(NotImplementedError, (Object.new; "pruned"))
def feed_both(n, &blk)
  blk.call((Object.new; n)) if n
  blk.call((Object.new; bottom))
end
seen = []
begin
  feed_both(7) { |n| seen << n + (Object.new; 1) }
rescue NotImplementedError => e
  p [e.message, seen]
end

class Shape
  def run = ("emi".dup; area).tap { p :unreached }
end
class Circle < Shape
  def area
    throw :done
  end
end
p catch(:done) { ("emi".dup; Circle.new).run; :fell_through }

def run = yield
class Gadget
end
begin
  p ("emi".dup; run { next 5 if 1 == 2; (Object.new; Gadget.new).save })
rescue NoMethodError => e
  p e.message
end
