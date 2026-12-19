# A dispatch table in an ivar (`@t[0][j]`) is read as an Integer only when
# every store into it answers one. A store from any class whose instances
# the read may hold counts: a subclass's, a superclass's, an included
# module's. A sibling class's store writes another object's table.
class SubA
  def initialize
    @t = [nil, nil]
    fill
  end
  def fill = @t[0] = method(:a)
  def a(x) = x + 1
  def g(j) = @t[0][j]
end
class SubB < SubA
  def fill = @t[0] = method(:s)
  def s(x) = x.to_s
end
p SubA.new.g(3), SubB.new.g(3)

class SupA
  def initialize
    @t = [nil, nil]
    fill
  end
  def fill = @t[0] = method(:s)
  def s(x) = x.to_s
end
class SupB < SupA
  def fill2 = @t[0] = method(:a)
  def a(x) = x + 1
  def g(j) = @t[0][j]
end
b = SupB.new
p b.g(3)
b.fill2
p b.g(3)

module ModF
  def fill = @t[0] = method(:s)
  def s(x) = x.to_s
end
class ModA
  def initialize
    @t = [nil, nil]
    @t[0] = method(:a)
  end
  def a(x) = x + 1
  def g(j) = @t[0][j]
end
class ModB < ModA
  include ModF
end
m = ModB.new
p m.g(3)
m.fill
p m.g(3)

class SibA
  def initialize = @t = [nil, nil]
  def g(j) = @t[0][j]
end
class SibB < SibA
  def fill = @t[0] = method(:a)
  def a(x) = x + 1
end
class SibC < SibA
  def fill = @t[0] = method(:a)
  def a(x) = x * 2
end
x = SibB.new; x.fill
y = SibC.new; y.fill
p x.g(3) + y.g(3)
