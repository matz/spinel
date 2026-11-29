# defined? (and respond_to?) of one of Object's methods on a slot that may hold
# an object of a BasicObject subclass or a Hash: nil for the blank slate
# that lacks it, "method" for one that defines it or for the Hash. It
# answered "method" for every object once the slot was boxed.
class Blank < BasicObject
  def hi = 1
end
class Own < BasicObject
  def freeze = self
end
b = Blank.new
b = {} if ARGV.size > 99
p defined?(b.freeze), defined?(b.inspect), defined?(b.equal?(1)), defined?(b.hi)
h = {}
h = Blank.new if ARGV.size > 99
p defined?(h.freeze), h.respond_to?(:freeze)
x = [Blank.new, Own.new, {}][ARGV.size]
y = [Own.new, Blank.new][ARGV.size]
p defined?(x.freeze), defined?(y.freeze), defined?(y.to_s)
