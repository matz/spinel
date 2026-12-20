class Base
  def to_str = "base"
end
class Child < Base
  def to_str = "child"
end
def convert(obj)
  p String.try_convert(obj)
end
v = Child.new
convert(v)
class Child
  remove_method :to_str
end
convert(v)
class Child
  def to_str = "new"
end
convert(v)
class Child
  undef_method :to_str
end
convert(v)
