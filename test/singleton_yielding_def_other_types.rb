# A yielding method defined on one object answers from its def on: the class's runs until then, and for a dup.
class Bag
  def g
    return :none unless block_given?
    r = yield "a"
    r.to_s + "!"
  end
  def acc = [1, 2].map { |x| yield x }
end
def f(o)
  o.acc { |x| return x if x > 1 }
  :end
end
b = Bag.new
p b.g { |s| s * 2 }, b.g, b.acc { |x| x + 1 }, f(b)
def b.g
  return :mine unless block_given?
  yield(3).to_s
end
def b.acc = [yield(8), super { |x| yield x }]
p b.g { |s| s * 2 }, b.g, b.acc { |x| x + 1 }, f(b)
x = b.g { |s| break :broke }
p x
c = b.dup
p c.g { |s| s * 2 }, c.g, c.acc { |x| x + 1 }
