# Data.new refuses more values than members before an initialize taking a rest sees them.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def say(x)
  puts "say #{x}"
  x
end
M = Data.define(:a, :b) do
  def initialize(*r, **k)
    p [r, k]
    super(*r, **k)
  end
end
t(1) { M.new(1, 2) }
t(2) { M.new(say(1), say(2), say(3)) }
t(3) { M.new(1) }
t(4) { M.new(a: 1, b: 2) }
t(5) { x = [1, 2, 3]; M.new(*x) }
t(6) { M[1, 2, 3] }
t(7) { M.new({ a: 1, b: 2 }) }
t(8) { M.new }
class Sub < M
end
t(9) { Sub.new(1, 2, 3) }
t(10) { Sub.new(1, 2) }
K = Data.define(:a) do
  def initialize(a:) = super(a: a * 2)
end
t(11) { K.new(1, 2) }
t(12) { K.new(2) }
Empty = Data.define do
  def initialize(*r) = super()
end
t(13) { Empty.new(1) }
t(14) { Empty.new }
t(15) { [1].each { |x| M.new(x, x, x) } }
