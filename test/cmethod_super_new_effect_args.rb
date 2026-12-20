# A class method a subclass reaches through `super` (or inherits) builds
# the class it was called on when its bare `new` takes arguments with an
# effect, `new((Object.new; s))`: the arguments run once, ahead of the
# choice of the class.
class Base
  attr_reader :r
  def initialize(ref, b: 1)
    @r = ref
    @b = b
  end
  def b = @b
  def self.parse(s)
    new((Object.new; s))
  end
  def self.loud(s)
    new((puts "once"; s), b: (puts "kw"; 2))
  end
end
class Sub < Base
  def self.parse(s)
    super(s)
  end
end
class Sub2 < Base
  def initialize(x, b: 0)
    @r = x * 2
    @b = b + 10
  end
end
p Sub.parse("d").class, Base.parse("e").class, Sub2.parse("f").r
x = Sub.loud("g")
p x.class, x.r, x.b
y = Sub2.loud("h")
p y.class, y.r, y.b
