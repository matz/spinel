# A class macro that prepends a module it makes, whose methods call super.
module Memo
  def memoize(name)
    prepend(Module.new { define_method(name) { |*a| (@memo ||= {})[[name, a]] ||= super(*a) } })
  end
end

class Calc
  extend Memo
  def sq(n) = (puts "sq"; n * n)
  def cu(n) = (puts "cu"; n * n * n)
  memoize :sq
  memoize :cu
end
c = Calc.new
p c.sq(3), c.sq(3), c.cu(2), c.cu(2)

# the module in a local first, and two of them on one method
module Wrap
  def wrap(name, tag)
    m = Module.new do
      define_method(name) { "#{tag}(#{super()})" }
    end
    prepend m
  end
end

class Page
  extend Wrap
  def body = "x"
  wrap :body, "a"
  wrap :body, "b"
end
puts Page.new.body

# a list of names, with every kind of argument handed on
module Trace
  def trace(*names)
    prepend(Module.new do
      names.each do |n|
        define_method(n) { |*a, **k, &b| puts "> #{n}"; r = super(*a, **k, &b); puts "< #{n}"; r }
      end
    end)
  end
end

class Shop
  extend Trace
  trace :buy, :each_item
  def buy(what, count: 1) = "#{count} #{what}"
  def each_item = yield("tea")
end
s = Shop.new
puts s.buy("tea", count: 2)
s.each_item { |i| puts i }

# a superclass's own macro, over an inherited method and over one of the class
class Base
  def self.shout(name)
    prepend(Module.new { define_method(name) { "#{super()}!" } })
  end
  def hi = "base"
end

class Kid < Base
  shout :hi
end

class Own < Base
  def hi = "own"
  shout :hi
end
puts Base.new.hi, Kid.new.hi, Own.new.hi

# an included one, below the class's method
module Attr
  def attr(name)
    mod = Module.new do
      define_method(name) { @h ||= name.to_s }
      define_method("#{name}=") { |v| @h = v }
    end
    include mod
  end
end

class User
  extend Attr
  attr :nick
  def nick = "<#{super}>"
  def nick=(v)
    super(v.upcase)
  end
end
u = User.new
puts u.nick
u.nick = "bob"
puts u.nick

# no method above it
class Bare
  extend Wrap
  wrap :gone, "g"
end
begin
  Bare.new.gone
rescue NoMethodError => e
  puts e.message
end
