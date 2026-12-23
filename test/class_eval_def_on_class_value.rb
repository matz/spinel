# k.class_eval { def m }, k a class held in a variable
class Base
  def hi = "old"
end
class Sub < Base; end
class Deep < Sub
  def hi = "deep " + super
end
module Mix; end
class Uses
  include Mix
end

def install(k)
  k.class_eval { def hi = "new #{self.class}" }
end
p Sub.new.hi, Deep.new.hi, Uses.new.respond_to?(:hi)
p install(Base)
p Sub.new.hi, Deep.new.hi, Sub.new.public_send(:hi), Uses.new.respond_to?(:hi)
install(Mix)
p Uses.new.hi, Mix.method_defined?(:hi)

class Maker
  LIMIT = 4
  def self.make(k)
    k.module_eval do
      def limit(n = 1) = LIMIT * n
    end
  end
  def self.itself_too = make(self)
end
p Uses.new.respond_to?(:limit), Maker.make(Uses), Uses.new.limit(2), Maker.new.respond_to?(:limit)
p Maker.itself_too, Maker.new.limit, Maker.singleton_methods.sort

begin
  install(4)
rescue NoMethodError => e
  puts e.message
end

# attr_* beside it
class Point; end
class Point3 < Point; end
def accessors(k) = k.class_eval { attr_accessor :x, "y"; attr_reader :x2; def sum = x + y }
p Point.new.respond_to?(:x), Point3.new.respond_to?(:y=)
accessors(Point)
pt = Point3.new
pt.x = 3
pt.y = 4
p pt.sum, pt.x2, Point3.method_defined?(:y), Point.respond_to?(:x)
