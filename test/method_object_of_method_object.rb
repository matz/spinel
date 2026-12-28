# A Method's own methods can be taken as Methods, unbound and bound again,
# like any other object's.
f = 5.method(:+)
g = f.method(:call)
p g.call(3), g.owner, g.name, g.arity, g.receiver == f
p g.unbind.bind(6.method(:-)).call(2)
p f.method(:arity).call, f.method(:name).call, f.method(:receiver).call
p f.method(:arity).unbind.bind(f).call
p [1, 2].map(&f.method(:call)), f.method(:[]).call(4), f.method(:===).call(5)
p g.to_proc.call(1), g.method(:call).call(3)
p f.method(:==).owner, f.method(:hash).owner, f.method(:then).owner
p f.method(:>>).call(proc { |x| x * 2 }).call(1)
begin
  f.method(:nope)
rescue NameError => e
  puts e.message
end

def with_key(a, k: 2) = a + k
def with_block = yield(3)
p method(:with_key).method(:call).call(1, k: 5)
p(method(:with_block).method(:call).call { |x| x + 1 })

u = f.unbind
p u.method(:arity).owner, u.method(:name).call

# an Array's push, unbound in a local
h = [1].method(:push).unbind
p h.bind([2]).call(3)
p h.bind(["b"]).call("c")

# Comparable's == comes ahead of BasicObject's
class Same
  include Comparable
  def <=>(other) = 0
end
m = Same.new.method(:==)
p m.owner, m.arity, m.call(Same.new)

class Own
  include Comparable
  def <=>(other) = 0
  def ==(other) = false
end
p Own.new.method(:==).owner, Own.new.method(:==).call(Own.new)

# an accessor's Method on a boxed value
class Failed < StandardError
  attr_accessor :list
end
class Other < StandardError
  attr_accessor :list
end
[Failed, Other].each do |k|
  begin
    raise k
  rescue => e
    w = e.method(:list=)
    w.call(4)
    p w.arity, e.method(:list).arity, e.method(:list).call
  end
end
