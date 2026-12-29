# A receiver or argument that runs a visibility word is seen by the call it is
# part of, as CRuby looks the method up after evaluating them.
class Base
  private def a = 7
  private def f(x) = x
end

class Held < Base
  def self.open!
    public :a, :f
    1
  end
  def self.make
    open!
    new
  end
end
u = Held.new
p Held.make.a
class Sent < Base
  def self.open!
    public :a, :f
    1
  end
  def self.make
    open!
    new
  end
end
p Sent.make.public_send(:a)
class Passed < Base
  def self.open!
    public :f
    1
  end
end
v = Passed.new
p v.f(Passed.open!)
class Given < Base
  def self.open!
    public :f
    2
  end
end
w = Given.new
p w.public_send(:f, Given.open!)

# A keyword's key, and an operand whose value is nil, run ahead of the test too.
class KeyBase
  private def g(k) = k
  private def h(x) = 7
end
class KeyUnder < KeyBase
  def self.key
    public(:g)
    :x
  end

  def self.open!
    public :h
    nil
  end
end
p KeyUnder.new.g(KeyUnder.key => 1)
p KeyUnder.new.h(KeyUnder.open!)

# A splat's elements are taken before a later operand changes the Array.
class SplatBase
  private def all(*a) = a
end
class SplatUnder < SplatBase
  def self.open! = public(:all)
end
SplatUnder.open!
xs = [1, 2]
p SplatUnder.new.all(*xs, xs.pop)
