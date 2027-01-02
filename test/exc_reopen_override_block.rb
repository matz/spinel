# a block given to a reopened exception's method sees what a subclass's override yields as well
class StandardError
  def pk = yield(1.5)
  def two = yield(10, 2)
  def txt = yield("ab")
  def many = yield(*[5, 6])
  def none = yield(nil)
  def zip = yield(10, 2)
end
class Own < StandardError
  def pk = yield(10)
  def two = yield(7)
  def txt = yield([3, 4], :z)
  def many = yield("11", 2)
  def none = yield(message)
  def zip = yield(1, 2, 3)
end
class Third < StandardError
  def two = yield(1, 2, 3)
end
def m1(x) = [:m1, x]
def m2(x, y = 9) = [:m2, x, y]
def show
  p yield
rescue NoMethodError, ArgumentError, TypeError => z
  puts z.class
end
[StandardError, Own, Third].each do |k|
  begin
    raise k
  rescue => e
    show { e.pk(&method(:m1)) }
    show { e.pk { |x| [x, x + 1] } }
    show { e.txt(&method(:m2)) }
    show { e.none(&method(:m1)) }
    show { e.two(&:to_s) }
    show { e.two(&:+) }
    show { e.two(&method(:m2)) }
    show { e.two { |x, y| [x, y] } }
    show { e.many(&:to_i) }
    show { e.none(&:inspect) }
    show { e.none(&:+) }
    show { e.zip { |x, y| [x, y] } }
    show { e.zip { |*x| x } }
  end
end
show { StandardError.new.two(&:to_s) }
show { Own.new.two(&:to_s) }
show { Own.new.pk(&method(:m1)) }

# more values than five, a splat, and an operator's arity
class IndexError
  def six = yield([], 1, 2, 3, 4, 5)
  def twelve = yield([], 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11)
  def ten = yield(*[[], 1, 2, 3, 4, 5, 6, 7, 8, 9])
  def few = yield(*[[], 1, 2])
  def vary(n) = n == 0 ? yield([], 1) : n == 1 ? yield([], 1, 2, 3, 4, 5, 6) : yield([], 1, 2, 3, 4, 5, 6, 7)
  def meta(&b) = [b.lambda?, b.arity]
  def buf = (s = +"q"; s << "z" if yield(1); s)
end
class Few < IndexError
  def six = yield([])
  def ten = yield([1])
  def few = yield([1], 4)
  def vary(n) = yield([], n)
end
[IndexError, Few].each do |k|
  begin
    raise k
  rescue => e
    show { e.six(&:push) }
    show { e.twelve(&:push) }
    show { e.few(&:push) }
    3.times { |i| show { e.vary(i, &:push) } }
    show { e.meta(&:+) }
    show { e.meta(&:to_s) }
    show { e.buf { true }.upcase }
    show { "xqz".index(e.buf { true }) }
    # (a splat of more than five values, IndexError's own ten: the nine, or a refusal)
    want = k == Few ? [1] : [1, 2, 3, 4, 5, 6, 7, 8, 9]
    begin
      r = e.ten(&:push)
      puts r == want ? "all" : r.inspect
    rescue NotImplementedError
      puts k == Few ? "refused" : "all"
    end
  end
end
show { IndexError.new.meta(&:+) }

# a self-call in the reopened class that reaches the override
class NameError
  def twice(x) = x * 2
  def opt(x, y = 0) = [x, y]
  def one = yield(1)
  def pair = yield(10, 2)
  def go = one(&method(:twice))
  def go2 = pair(&method(:opt))
  def go3 = pair(&:to_s)
  def go4 = self.pair(&:+)
  def go5 = pair { |x, y| [x, y] }
end
class Mine < NameError
  def one = yield("s")
  def pair = yield(7)
end
[NameError.new, Mine.new].each do |e|
  show { e.go }
  show { e.go2 }
  show { e.go3 }
  show { e.go4 }
  show { e.go5 }
end
show { Mine.new.go }

# zip and map on a value the program may hold as its own subclass
class RuntimeError
  def zip = yield(10, 2)
  def map = yield(10, 2)
end
class Plain < RuntimeError; end
show { RuntimeError.new.zip { |a, b| [a, b] } }
show { RuntimeError.new.zip(&:to_s) }
show { RuntimeError.new.map(&:to_s) }
show { (begin; raise Plain; rescue => e; e; end).zip { |a, b| b } }
