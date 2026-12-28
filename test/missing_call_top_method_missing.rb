# A call in a top-level method of a name that only a class defines, in a program
# whose main has a method_missing: that one takes the call.
class Has
  def ghost(x) = x + 1
  def twice(x) = yield(x) * 2
end

def method_missing(n, *a, &b)
  return [n, a, b ? b.call(9) : nil] if n.to_s.start_with?("gh", "tw")
  raise NoMethodError, "no #{n}"
end

def respond_to_missing?(n, p = false) = n.to_s.start_with?("gh", "tw")

def one(x) = ghost(x)
def block(x) = twice(x) { |v| v + 1 }
def down(n) = n == 0 ? ghost(n) : down(n - 1)
def default(a, b = ghost(a), *c, k: ghost(0)) = [a, b, c, k]

p one(1), block(2), down(3)
p Has.new.ghost(4), Has.new.twice(3) { |v| v }
p default(1), default(1, 2, 3, k: 4)
p [1, 2].map { |v| one(v) }
p method(:one).call(7)
