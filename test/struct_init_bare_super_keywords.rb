# A bare `super` in a Struct's or Data's initialize(**kw) passes the keywords
# on, as `super(**kw)` does: in a plain Struct, a keyword_init one and a
# keyword_init: false one (which takes them as one Hash), and also from the
# block of a builtin call in the method body.

class P < Struct.new(:x, :y)
  def initialize(**kw) = super
end
p P.new(x: 1, y: 2)

S1 = Struct.new(:x, :y, keyword_init: false)
class Q1 < S1; def initialize(**kw) = super; end
p Q1.new(x: 1, y: 2)

class Q2 < Struct.new(:x, :y)
  def initialize(**kw)
    kw[:y] = 9
    super
  end
end
p Q2.new(x: 1)

class Q3 < Struct.new(:x, :y)
  def initialize(**kw)
    kw = {x: 7}
    super
  end
end
p Q3.new(x: 1, y: 2)

class Q5 < Struct.new(:x, :y)
  def initialize(**kw)
    [1].each { [2].map { super } }
  end
end
p Q5.new(x: 5, y: 6)

class Q6 < Struct.new(:x, :y); def initialize(**kw) = tap { |o| super }; end
p Q6.new(y: 6)

class Q7 < Struct.new(:x, :y); def initialize(**kw) = super; end
p Q7.new

D5 = Data.define(:a, :b) do
  def initialize(**kw)
    [1].each { super }
  end
end
p D5.new(a: 1, b: 2)

D1 = Data.define(:a) do
  def initialize(**kw) = kw.empty? ? super(a: 0) : [kw].each { super }
end
p D1.new(a: 1), D1.new

S8 = Struct.new(:x, keyword_init: true)
class Q8 < S8; def initialize(**kw) = 2.times { super }; end
p Q8.new(x: 8)

class Q9 < Struct.new(:x, :y)
  def initialize(**opts)
    super
    self.y ||= :d
  end
end
p Q9.new(x: 1), Q9.new(x: 1, y: 2)

# a program method that runs the block with another self keeps the old rule:
# the program still builds
class O; end
class QA < Struct.new(:x, :y)
  def run(&b) = O.new.instance_exec(&b)
  def initialize(**kw)
    run { super }
  end
end
p QA
