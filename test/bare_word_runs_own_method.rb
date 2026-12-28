# A bare `attr`, `private`, `attr_reader` or another class-body word in an
# instance method's body is a call of the object's own method of that name,
# as self is the object there: it compiled as the class-body word and did
# nothing (`module_function` raised NameError). A class body's word still
# declares, beside an instance method of the same name.
class Action
  attr_reader :log

  def initialize = @log = []
  def attr(x = :none) = (@log << [:attr, x]; x)
  def private(*names) = (@log << [:private, names]; :priv)
  def attr_reader(n) = (@log << [:attr_reader, n]; n)
  def module_function = (@log << [:module_function]; :mf)
  def extend(m) = (@log << [:extend, m]; self)

  def go
    attr
    v = attr(3)
    private :a, :b
    attr_reader :name
    w = module_function
    extend(:mod)
    [1].each { attr(:in_block) }
    [v, w]
  end
end

class SubAction < Action
  def again = attr(:sub)
end

a = Action.new
p a.go
p a.log
s = SubAction.new
p s.again
p s.log
