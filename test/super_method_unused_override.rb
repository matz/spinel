# An unrelated parent lookup must not make an unused definition reachable.
class Parent
  def saved = :base
  def cap = method(:saved)
end
class Middle < Parent
  def read = eval("41")
end
class Child < Middle
  def read = 3
  alias saved read
end
parent = Parent.new
Child.new
p parent.cap.call
p parent.method(:class).super_method.nil?
class Middle
  def read = 2
end
