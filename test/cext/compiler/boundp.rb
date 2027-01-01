require_relative "boundp"
class Parent
  def visible = 1
  protected
  def guarded = 2
  private
  def hidden = 3
end
class Child < Parent
  undef_method :visible
end
p Bound.query(Parent, :visible)
p Bound.query(Parent, :guarded)
p Bound.query(Parent, :hidden)
p Bound.query(Parent, :missing)
p Bound.query(Child, :visible)
p Bound.query(Child, :hidden)
p Bound.query(Array, :map)
module Helper
  def perform = 4
end
p Bound.query(Helper, :perform)
