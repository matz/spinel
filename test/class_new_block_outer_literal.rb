# A Class.new or Module.new block that reads outer locals holding literals,
# and a module held by a local and mixed in by the next statement.

names = %w[red green]
Colors = Module.new do
  names.each { |n| define_method(n) { |s = "-"| "#{n}:#{s}" } }
end
class A
  include Colors
end
p A.new.red, A.new.green("x")

pre = "get"
lim = 3
Reader = Module.new do
  define_method("#{pre}_lim") { lim + 1 }
  define_method(:lim) { lim }
  define_method(:label) { "<#{pre}>" }
end
class B
  include Reader
end
p B.new.get_lim, B.new.lim, B.new.label

class Base
  def hi = :hi
end
def build
  keys = { one: 1, two: 2 }
  k = Class.new(Base) do
    keys.each { |n, v| define_method(n) { v } }
  end
  k.new
end
p build.one, build.two, build.hi

# the module's method is behind the class's own
class C
  mod = Module.new do
    %i[red green].each { |n| define_method(n) { n.to_s } }
  end
  include mod
  def red = super.upcase
end
p C.new.red, C.new.green

class D
  words = %i[up down]
  m = Module.new do
    words.each { |n| define_method(n) { n } }
  end
  extend m
end
p D.up, D.down

# a String read as a value keeps its one object
class E
  word = +"ab"
  p word << "c"
  mod = Module.new { def go = 1 }
  prepend mod
  def go = 2
end
p E.new.go
