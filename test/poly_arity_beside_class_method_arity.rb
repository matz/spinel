# A program's class method named arity that answers nil types a Proc or
# Method value's #arity Integer? (or poly where it meets a String); the
# builtin arm's Integer goes into that slot.
class Counter
  def self.arity(given = 0)
    raise ArgumentError, "too many" if given > 1
  end
end

def two(a, b) = a + b

Counter.arity(1)
[->(a) { a }, method(:two)].each do |l|
  p l.arity == 1
  w = l.arity
  p w.nil?
  v = l.arity
  v = "many" if v.nil?
  p v
  p [l.arity, nil].compact
end
