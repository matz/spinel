# `**h` alone into `**k` is a copy of h with its instance variables, as Hash#dup makes, an empty h too, also where the
# call leaves the empty one out (a method name that a builtin has). `**nil, **h` and `**h, **g` are a plain Hash.
def show(name, k) = puts("#{name}| #{k.class} #{k} #{k.instance_variables}")
def rest(**k) = k
def pos(x, **k) = k
def size(**k) = k
def push(a: 1, **k) = k
def blk(h) = yield(**h)
def each_kw(**k)
  yield 1
  k
end

none = {}
none = { a: 1 } if ARGV[5]
none.instance_variable_set(:@n, 1)
h = { a: 1, b: 2 }
h.instance_variable_set(:@h, 1)
bare = {}
bare = { a: 1 } if ARGV[5]
[none, h, bare].each_with_index do |x, i|
  show("rest #{i}", rest(**x))
  show("pos #{i}", pos(1, **x))
  show("size #{i}", size(**x))
  show("push #{i}", push(**x))
  show("nil #{i}", rest(**nil, **x))
  show("empty lit #{i}", rest(**{}, **x))
  show("two #{i}", rest(**x, **none))
  show("yield #{i}", blk(x) { |**k| k })
  show("yield named #{i}", blk(x) { |a: 0, **k| k })
  show("each #{i}", each_kw(**x) { |y| y })
  show("again #{i}", rest(**rest(**x)))
end

class A
  attr_reader :k
  def initialize(**k) = @k = k
  def rest(**k) = k
  def pos(x, **k) = k
end
class B < A
  def initialize(a: 0, **k) = super
  def rest(a: 0, **k) = super
  def pos(x, **) = super
end
class C < A
  def rest(...) = super(...)
  def pos(...) = super
end
[none, h].each_with_index do |x, i|
  [A, B, C].each do |cl|
    o = cl.new(**x)
    show("new #{cl} #{i}", o.k)
    show("rest #{cl} #{i}", o.rest(**x))
    show("pos #{cl} #{i}", o.pos(1, **x))
    show("send #{cl} #{i}", o.send(:rest, **x))
    show("safe #{cl} #{i}", o&.rest(**x))
  end
end
pr = proc { |**k| k }
la = ->(a: 0, **k) { k }
[none, h].each_with_index do |x, i|
  show("proc #{i}", pr.call(**x))
  show("lambda #{i}", la.call(**x))
  show("proc. #{i}", pr.(**x))
  show("mcall #{i}", method(:rest).call(**x))
end
a = [1, 2, 3]
p a.size(**none), a.push(**none), a.first(**none)
