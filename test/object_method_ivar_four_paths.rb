# main's code, a class's code, a send and a Method take turns on one ivar: each sees what the others wrote, and
# the Array, the Hash and the String in it stay the one object
def count(i) = @n = (@n || 0) + i
def plus(i) = (@n ||= 0; @n += i)
def push(i) = (@a ||= []) << i
def put(k, v) = (@h ||= {})[k] = v
def text(s) = (@s ||= +"") << s
def any(v) = @v = v
def set?(_) = defined?(@n)
def list = @a
def hash_of = @h
class K
  def count_k(i) = count(i)
  def plus_k(i) = plus(i)
  def push_k(i) = push(i)
  def put_k(k, v) = put(k, v)
  def text_k(s) = text(s)
  def any_k(v) = any(v)
  def set_k = set?(0)
  def own(i) = (@a ||= []) << i
  def own_n = @n = (@n || 0) + 100
  def own_h(k, v) = (@h ||= {})[k] = v
  def lists = [@a, list, @h, hash_of]
  attr_reader :n, :a, :h, :s, :v
end
k = K.new
o = K.new
p set?(0), k.set_k, k.send(:set?, 0)
c = method(:count)
p count(1), k.count_k(10), k.send(:count, 1), c.call(1), send(:count, 1), count(1), k.own_n, k.n, @n
p plus(1), k.plus_k(1), k.send(:plus, 1), method(:plus).call(1), k.plus_k(1), k.n, @n
p set?(0), k.set_k, k.send(:set?, 0), o.set_k
a = push(1)
b = k.push_k(1)
method(:push).call(2)
k.send(:push, 2)
k.own(3)
send(:push, 3)
push(4)
k.push_k(4)
@a << 5
k.a << 5
p a, b, a.equal?(@a), b.equal?(k.a), a.equal?(push(6)), b.equal?(k.send(:push, 6)), b.equal?(k.own(7)), @a, k.a, k.lists[0].equal?(k.lists[1])
put(:x, 1)
h = k.h
k.put_k(:x, 10)
method(:put).call(:y, 2)
k.send(:put, "y", 20)
k.own_h(3, 30)
send(:put, 4, "z")
@h[5] = 5
p h, @h, k.h, k.lists[2].equal?(k.lists[3])
t = text("a")
u = k.text_k("b")
method(:text).call("c")
k.send(:text, "d")
text("e")
k.text_k("f")
p t, u, t.equal?(@s), u.equal?(k.s)
self.instance_variable_set(:@n, 1000)
k.instance_variable_set(:@n, 2000)
p count(1), k.count_k(1), k.send(:count, 1), self.instance_variable_get(:@n), k.instance_variable_get(:@n)
z = []
self.instance_variable_set(:@a, z)
k.instance_variable_set(:@a, z)
push(1)
k.push_k(2)
k.send(:push, 3)
method(:push).call(4)
k.own(5)
p z, self.instance_variable_get(:@a).equal?(z), k.instance_variable_get(:@a).equal?(k.a)
[1, "s", nil, [1], { a: 1 }, 2.5].each do |x|
  any(x)
  k.any_k(x)
  p @v, k.v, k.send(:any, [x]), k.v, method(:any).call(:q), @v
end
p o.push_k(9), o.n, o.a, k.a.size
