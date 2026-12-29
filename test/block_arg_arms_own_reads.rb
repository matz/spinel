# A block argument with a block written in one arm and a Method in the other:
# each arm the receiver's class picks reads its own copy of the variables
class Integer; def pl(x) = self + x; end
class TrueClass; def pl(x) = [:t, x]; end

def b(n) = n > 1

c = b(2)
x = 5
p [1, 2, 3].map(&(c ? c.method(:pl) : proc { |v| v * 2 }))
p [1, 2, 3].map(&(!c ? c.method(:pl) : proc { |v| v * 2 }))
p [[1, 2], [3]].map { |a| a.map(&(c ? x.method(:pl) : proc { |q| q })) }
[1, 2].each { |i| p [1, 2].map(&(i > 1 ? i.method(:pl) : ->(v) { v * i })) }

# a name only the run gives, sent to an object that answers through method_missing: its block is converted there too
class AnyName
  def method_missing(name, *args, &blk) = [name, args, blk ? blk.call(1) : :none]
  def respond_to_missing?(name, priv = false) = false
end
def sent(recv, name, callable) = recv.__send__(name, nil, &callable)
[proc { |x| x.to_s }, nil, :to_s].each do |callable|
  p sent(AnyName.new, "match", callable)
  p sent(AnyName.new, "other", callable)
end

# a converted nil is no block: the call takes its argument (AnyName's method_missing may answer a conversion)
def counted(recv, callable) = recv.count("a", &callable)
def counted_by_name(recv, name, callable) = recv.__send__(name, "a", &callable)
[["a", "b"], "abca"].each { |recv| p counted(recv, nil), counted_by_name(recv, "count", nil) }
class Twice
  def to_proc = proc { |x| [x, x] }
end
p sent(AnyName.new, "other", [Twice.new, :to_s][ARGV.size])

# an arm that holds a splatted list or a keyword in a temp of its own leaves the others theirs
class Listed
  def one(*a, **k) = [a, k, yield(1)]
end
list = [:one, 5]
def words = { z: "z".dup }
[Twice.new, :to_s].each do |t|
  p Listed.new.send(*list, &t)
  p Listed.new.send(*list, **words, &t)
  p AnyName.new.send(*list, &t)
end
