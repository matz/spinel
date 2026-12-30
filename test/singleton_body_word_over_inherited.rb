# A visibility word run by a method that `class << self` defines holds over an
# inherited method, as one run by a `def self.x` does.
class Base
  private def a = 7
  def b = 8
  def d = 10
end
class Under < Base
  class << self
    def open! = public(:a)
    def shut! = private(:b)
    def back! = private(:a)
    def reopen! = public(:b)
    def guard! = protected(:d)

    def maybe(x)
      public :a if x
    end
  end
end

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
def td(o)
  p o.respond_to?(:d)
  p o.d
rescue NoMethodError => e
  p e.class
end

ta(Under.new)
Under.maybe(false); ta(Under.new)
Under.maybe(true); ta(Under.new); ta(Base.new)
Under.back!; ta(Under.new)
Under.open!; ta(Under.new)
tb(Under.new)
Under.shut!; tb(Under.new); tb(Base.new)
Under.reopen!; tb(Under.new)
td(Under.new)
Under.guard!; td(Under.new); td(Base.new)

# `def self.x` and `class << self` words on one name, in either order.
class Mixed < Base
  def self.shut! = private(:b)
  class << self
    def open! = public(:b)
  end
end
tb(Mixed.new)
Mixed.shut!; tb(Mixed.new)
Mixed.open!; tb(Mixed.new)
p Mixed.new.public_send(:b)

# Over a method an included module has.
module Given
  def q = 3
end
class Taker
  include Given
  class << self
    def shut! = private(:q)
  end
end
p Taker.new.q
Taker.shut!
begin
  p Taker.new.q
rescue NoMethodError => e
  p e.class
end
