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

# A class written inside its superclass's body reads the method as it stands
# there, before a later word of that body.
class Outer
  def b = 8
  class Inner < Outer
    def self.shut! = private(:b)
  end
  private :b
end
inner = Outer::Inner.new
p inner.respond_to?(:b)
Outer::Inner.shut!
p inner.respond_to?(:b)

# A `def self.public` further down answers the word the method runs.
class Base
  private def z = 26
end
class Quiet < Base
  def self.open! = public(:z)
  def self.public(*names) = nil
end
quiet = Quiet.new
Quiet.open!
p quiet.respond_to?(:z)
begin
  p quiet.z
rescue NoMethodError => e
  p e.class
end
