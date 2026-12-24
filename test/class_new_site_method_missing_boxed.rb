# A method_missing a class made by Class.new inherits answers on its
# instance held boxed, whichever run of the site made the class.
class Shape
  def method_missing(name, *args) = name == :ghost ? :boo : super
end
def square = Class.new(Shape) { def area = 4 }
k = square
s = k.new
k = (k.is_a?(Integer) ? k + 0 : k)
p s.area, s.ghost

k2 = square
t = k2.new
k2 = (k2.is_a?(Integer) ? k2 + 0 : k2)
p t.area, t.ghost
p s.instance_of?(k), t.instance_of?(k), t.instance_of?(k2)
K = square
u = [K.new, 1][0]
p u.instance_of?(K), s.instance_of?(K)
begin
  s.other
rescue NoMethodError => e
  p e.name
end
