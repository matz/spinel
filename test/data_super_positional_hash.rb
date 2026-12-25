# Data#initialize takes a sole positional Hash as the keywords, also from `super`
def t
  yield
rescue ArgumentError => e
  p e.message
end

A = Data.define(:q, :r) do
  def initialize(*a) = super(*a)
end
t { p A.new(q: 1, r: 2), A.new(1, 2) }
t { p A.new(q: 1) }

B = Data.define(:q, :r) do
  def initialize(*a) = super
end
t { p B.new(q: 1, r: 2), B[1, 2] }

C = Data.define(:q, :r) do
  def initialize(h) = super(h)
end
t { p C.new(q: 1, r: 2) }

D = Data.define(:q) do
  def initialize(x = {q: 9}) = super
end
t { p D.new }

E = Data.define(:q) do
  def initialize(q:) = super({"q" => q})
end
t { p E.new(q: 7) }

F = Data.define(:q) do
  def initialize(q:) = super(*[{q: q}])
end
t { p F.new(q: "s"), F.new(q: "s").q.upcase }

G = Data.define(:q) do
  def initialize(q:) = super(q)
end
t { p G.new(q: 1) }

H = Data.define(:q) do
  def initialize(q:) = super(1, 2)
end
t { p H.new(q: 1) }

# a bare super passes a rest parameter as it stands there, also assigned again
I = Data.define(:q, :r) do
  def initialize(*a)
    a = [{q: 4, r: 5}]
    super
  end
end
t { p I.new(q: 1, r: 2), I.new(1, 2) }

J = Data.define(:q, :r) do
  def initialize(*a)
    a ||= nil
    a, x = [{q: 6, r: 7}], 1
    super
  end
end
t { p J.new(q: 1, r: 2) }

K = Data.define(:q, :r) do
  def initialize(*a)
    [1].each { a = [{q: 8, r: 9}] }
    super
  end
end
t { p K.new(q: 1, r: 2) }
