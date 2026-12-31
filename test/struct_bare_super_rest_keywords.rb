# A bare super in a Struct's own initialize that takes a rest, keywords, or more than there are members: CRuby's
# Struct#initialize takes the keywords as members, and raises for what no member takes.
def t
  p yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
Rest = Struct.new(:x, :y) do
  def initialize(*args)
    super
    self.y ||= 9
  end
end
t { Rest.new(1) }
t { Rest.new(1, 2) }
t { Rest.new(1, 2, 3) }
KwRest = Struct.new(:x, :y, keyword_init: true) do
  def initialize(**kw)
    super
    self.y ||= 9
  end
end
t { KwRest.new(x: 1) }
t { KwRest.new(x: 1, y: 2) }
t { KwRest.new(x: 1, z: 2) }
Opt = Struct.new(:x, :y) do
  def initialize(x, y = x * 2) = super
end
t { Opt.new(1) }
Kw = Struct.new(:x, :y) do
  def initialize(x:, y: 5) = super
end
t { Kw.new(x: 1) }
More = Struct.new(:x) do
  def initialize(x, extra) = super
end
t { More.new(1, 2) }
class Below < Struct.new(:x, :y)
  def initialize(*a, **k)
    super
    @seen = a.size
  end
  attr_reader :seen
end
t { Below.new(1, 2).seen }
t { Below.new(x: 3) }
A = Struct.new(:x, :y) do
  def initialize(x, y: 5) = super
end
t { A.new(1) }
t { A.new(1, y: 2) }
B = Struct.new(:x, :y) do
  def initialize(*, **) = super
end
t { B.new(1, 2) }
t { B.new(y: 1, x: 2) }
t { B.new(1, 2, 3) }
t { B.new(z: 1) }
C = Struct.new(:x, :y) do
  def initialize(*args, &blk)
    args = args.map { |a| a * 2 }
    super
    blk&.call(self)
  end
end
t { C.new(1, 2) { |s| s.y += 1 } }
t { C.new("a") }
D = Struct.new(:x, :y) do
  def initialize(x, y = nil, &b) = super
end
t { D.new(1) }
t { D.new(1, 2.5) }
E1 = Struct.new(:x, :y, keyword_init: true) do
  def initialize(x: 1, **rest) = super
end
t { E1.new }
t { E1.new(y: 3) }
t { E1.new(x: 5, z: 3) }
class Base < Struct.new(:x, :y)
  def initialize(*a)
    super
    @n = a.size
  end
  attr_reader :n
end
class Sub < Base
  def initialize(*a)
    super
    self.y = x
  end
end
t { Sub.new(3).n }
t { Sub.new(3) }
t { Sub.new(3, 4, 5) }
H = Struct.new(:x) do
  def initialize(*a)
    a << 7 if a.empty?
    super
  end
end
t { H.new }
t { H.new("s") }
J = Struct.new(:first, *%i[mid last]) do
  def initialize(*) = super
end
t { J.new(1, 2, 3) }
L = Struct.new(:x) do
  def initialize(a, b) = super(a, b)
end
t { L.new(1, 2) }
# `...` after a parameter, and a block parameter beside a keyword
Forward = Struct.new(:x, :y) do
  def initialize(x, ...) = super
end
t { Forward.new(1, 2) }
WithBlock = Struct.new(:x, :y) do
  def initialize(x, k: 2, &b) = super
end
t { WithBlock.new(1, k: 5) }
t { WithBlock.new(1) { 3 } }
Optional = Struct.new(:x, :y) do
  def initialize(x, y = 9, &b) = super
end
t { Optional.new(1) }
t { Optional.new(1, 2) { 3 } }
