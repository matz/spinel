# The body of a `class Class` reopening runs with self Class itself: it
# prints, names and compares as Class.
class Class
  p self
  p name
  p self.inspect
  p self == Class
  p self.equal?(Class)
  p self.class
  p "#{self}"
  def hello = "hi #{name}"
end
p String.hello
class String
  p self
  p self == String
end
