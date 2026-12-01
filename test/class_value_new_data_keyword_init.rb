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
