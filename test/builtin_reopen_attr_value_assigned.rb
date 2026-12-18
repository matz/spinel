# An attr_* in a builtin class's reopening whose value is assigned
# defines the methods as the statement does, and answers their names.
class Object
  x = attr_writer :aw
  p x
end
class Foo; end
f = Foo.new
f.aw = 3
p f.instance_variable_get(:@aw)

class String
  y = attr_accessor :tag
  p y
end
s = +"a"
s.tag = 1
p s.tag
