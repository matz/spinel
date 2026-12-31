# A class macro that prepends a module it makes and answers a value after it, and one called with a definition.
module Memo
  def memoize(name)
    prepend(Module.new { define_method(name) { |*a| (@memo ||= {})[[name, a]] ||= super(*a) } })
    name
  end
end

class Calc
  extend Memo
  def sq(n) = (puts "sq"; n * n)
  memoize :sq
  memoize def cu(n) = (puts "cu"; n * n * n)
  memoize(def half(n)
    puts "half"
    n / 2.0
  end)
end
c = Calc.new
p c.sq(3), c.sq(3), c.cu(2), c.cu(2), c.half(5), c.half(5)

# the module in a local, and self or nil as the value
module Wrap
  def wrap(name)
    m = Module.new { define_method(name) { "w" + super() } }
    prepend m
    self
  end

  def star(name)
    prepend(Module.new { define_method(name) { "*" + super() } })
    nil
  end
end

class Page
  extend Wrap
  def self.method_added(n) = puts("added #{n}")
  def body = "x"
  wrap :body
  star :body
  star def foot = "f"
  def show = secret
  private
  wrap def secret = "s"
end
puts Page.new.body, Page.new.foot, Page.new.show

# a memoized def whose body makes a class
class Maker
  extend Memo
  memoize def build
    Class.new { def answer = 42 }
  end
end
m = Maker.new
p m.build.new.answer, m.build.equal?(m.build)
