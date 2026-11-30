# The leading parameter of a class-owned def is its first argument, not its
# self. Binding `add` to an unproven String used to take `n`'s slot for
# self, so the receiver the Method kept was nil and `length` answered
# NoMethodError.
class String
  def add(n) = n + length
end

v = ["ab", 3].first
p String.instance_method(:add).bind(v).call(5)

# same bound Method, called twice keeps the same receiver
m = String.instance_method(:add).bind(["abc", 9].first)
p m.call(1)
p m.call(2)
