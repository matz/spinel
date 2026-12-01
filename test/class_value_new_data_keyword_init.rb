# spinel: gc-stress
# Data's `new` and `[]` hand their positional arguments to the class's own
# initialize as keywords named by the members. On a boxed receiver or a
# Class value the arm passed them as positionals, so an initialize taking
# keywords raised ArgumentError ("wrong number of arguments (given 1,
# expected 0; required keyword: a)").
P = Data.define(:a) do
  def initialize(a:) = super(a: a + 1)
end
# the keywords in another order than the members, and a default
Q = Data.define(:a, :b) do
  def initialize(b: 7, a:) = super(a: a * 2, b: b + 1)
end
# a `**` rest takes the members no keyword names
R = Data.define(:a, :b) do
  def initialize(a:, **kw) = super(a: a, b: kw)
end
# a keyword for the first member only
U = Data.define(:a, :b) do
  def initialize(a:) = super(a: a, b: 0)
end
# a keyword that takes a value of more than one class
V = Data.define(:v) do
  def initialize(v:) = super(v: [v])
end
# a subclass with an initialize of its own, and one that inherits it
class P2 < P
  def initialize(a:) = super(a: a * 10)
end
class P3 < P
end
# a nil default only a positional gives a value, beside an Integer write
N = Data.define(:x) do
  def initialize(x: nil)
    @seen = 0
    @seen = x
  end
  def seen = @seen
end
# objects of two classes and a nil, and a nil for a keyword holding an Integer
class A; def hi = "A"; end
class B; def hi = "B"; end
O = Data.define(:o, :n) do
  def initialize(o:, n: 0) = super(o: o, n: n)
  def greet = o ? o.hi : "none"
end
# an Array the initialize appends to, and an empty Hash for the `**` rest
L = Data.define(:items) do
  def initialize(items:)
    items << "s"
    super(items: items)
  end
end
H = Data.define(:payload) do
  def initialize(**kw)
    kw[:payload][1] = 2
    super(payload: kw[:payload])
  end
end
# an ordinary class: a `[]` supplies no keyword of its initialize
class C
  def initialize(x: nil)
    @seen = 0
    @seen = x
  end
  def seen = @seen
end
# a Struct's initialize takes them as positionals, as before
S = Struct.new(:a) do
  def initialize(a) = super(a + 1)
end

def try
  yield
rescue ArgumentError => e
  p [e.class, e.message]
end

# a boxed receiver
[P, S].each do |k|
  p k[1]
  p k.new(2)
end
[Q, [10, 20, 30]].each do |k|
  p k[1]
  p k[1, 2]
end
x = [Q, 0][ARGV.size]
p x.new(3)
p x.new(3, 4)
y = [R, 0][ARGV.size]
p y[1, 2]
p y.new(1)

# a Class value
def pick(i) = i == 0 ? P : Q
p pick(0).new(4)
p pick(1).new(4, 5)
p pick(0)[5]
p pick(1)[5]
[P2, P3].each do |k|
  p k.new(1)
  p k[2]
end
def wrap(i) = i == 0 ? V : P
p wrap(0).new(1)
p wrap(0).new("s")
p V.new(v: :t)

# CRuby's errors: more arguments than members, a required keyword no
# argument names, a member no keyword takes
u = [U, 0][ARGV.size]
p u.new(1)
try { p x.new(1, 2, 3) }
try { p u.new(1, 2) }
try { p pick(0).new(1, 2) }
z = [Data.define(:a, :b) { def initialize(a:, b:) = super }, 0][ARGV.size]
p z.new(1, 2)
try { p z.new(1) }

# the analysis pairs each argument with the keyword of its member's name
n = [N, 0][ARGV.size]
p n.new("value").seen, n.new(7).seen, n["aref"].seen
o = [O, 0][ARGV.size]
p o.new(A.new).greet, o.new(B.new, 1).greet, o.new(nil).greet, o.new(A.new, nil).n
a = [1]
l = [L, 0][ARGV.size]
p l.new(a), a
h = {}
hk = [H, 0][ARGV.size]
p hk.new(h), h

# a boxed argument, for a keyword that holds values of more than one class
bv = [2, "s"][ARGV.size]
vk = [V, 0][ARGV.size]
p vk[bv], vk.new(bv)
# a `[]` with a splat beside an ordinary class's nil default
idx = [1]
p a[*idx], C.new.seen, C.new(x: 3).seen
