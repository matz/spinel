# A visibility word a class method makes over an inherited method holds once the
# method has run.
class Base
  private def a = 7
  def b = 8
end
class Under < Base
  def self.open! = public(:a)
  def self.shut! = private(:b)
  def self.maybe(x)
    public :a if x
  end
  def self.back! = private(:a)
end
class Lower < Under; end

def ta(o)
  p o.respond_to?(:a)
  p o.a
rescue NoMethodError => e
  p e.class
end
def tb(o)
  p o.respond_to?(:b)
  p o.b
rescue NoMethodError => e
  p e.class
end

ta(Under.new)
Under.maybe(false); ta(Under.new)
Under.maybe(true); ta(Under.new); ta(Lower.new); ta(Base.new)
Under.back!; ta(Under.new)
Under.open!; ta(Under.new)
tb(Under.new)
Lower.shut!; tb(Under.new); tb(Base.new)
Under.shut!; tb(Under.new); tb(Base.new)

# A superclass that changes the method later answers as before.
class Root
  private def c = 9
end
class Leaf < Root
  def self.open! = public(:c)
end
class Root; public :c; end
p Leaf.new.c
Leaf.open!
p Leaf.new.c
