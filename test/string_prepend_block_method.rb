# A String method that takes a block, shadowed by a prepended module's
# method of another signature, called with a block
module Around
  def try(&blk) = blk.call(self)
  def wrap(*rest, &blk) = "<" + super(&blk) + ">"
  def pick(n, &blk) = blk ? super : "none"
end
class String
  def try = yield(self)
  def wrap = yield(self)
  def pick(n) = yield(self[n])
  prepend Around
end
p "z".try { |x| x + "!" }
p "z".try { |x| x.size }
p "z".wrap { |x| x * 2 }
p "abc".pick(1) { |x| x.upcase }
p "abc".pick(1)
[1, "q"].each { |o| p o.try { |x| x + "?" } if o.is_a?(String) }
