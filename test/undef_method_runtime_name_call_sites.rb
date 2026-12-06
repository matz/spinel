# An undef_method by a name the run gives takes the method away from every
# call that reaches it: a direct call, a call with a block, a call with
# defaults and keywords, a `&:name`, a send by a name the run gives, and a
# super from a subclass's own method, each raising NoMethodError in the
# class the undef ran on and below, while the other classes still answer.
class Shape
  def self.drop(*names) = names.each { |n| undef_method(n) }
  def area = 0
  def each_side
    yield 1
    yield 2
  end
  def label(prefix = "s", sep: ":") = "#{prefix}#{sep}shape"
  def name = "shape"
  def kind = "shape"
end
class Sq < Shape
  def area = 4
  def kind = "sq/" + super
end
def attempt
  r = yield
  p r
rescue NoMethodError => e
  puts e.message
end
s = Shape.new
q = Sq.new
shapes = [s, q]
attempt { shapes.map(&:area) }
attempt { s.each_side { |x| print x }; puts }
attempt { s.label }
attempt { q.kind }
list = ["each_side", :label, :name, "ki" + "nd"]
Sq.drop(list[0])
attempt { s.each_side { |x| print x }; puts }
attempt { q.each_side { |x| print x }; puts }
Shape.drop(list[1])
attempt { s.label }
attempt { q.label("t", sep: "-") }
Sq.drop(list[2])
attempt { s.name }
attempt { q.name }
attempt { shapes.map { |x| x.send(list[2]) } }
Shape.drop(:area)
attempt { shapes.map(&:area) }
attempt { s.area }
Shape.drop(list[3])
attempt { q.kind }
attempt { s.kind }
