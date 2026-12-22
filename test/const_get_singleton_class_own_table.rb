# const_get and const_defined? on X.singleton_class read the singleton
# class's own table, empty here, and its ancestors (Class, Module, Object):
# X's own constant is not found, a top-level one is.
class X
  R = 2
end

p X.singleton_class.const_defined?(:R, false)
p X.singleton_class.const_defined?(:Q, false)
p X.singleton_class.const_defined?(:R)
begin
  p X.singleton_class.const_get(:R, false)
rescue NameError => e
  p e.message
end
begin
  p X.singleton_class.const_get(:Q, false)
rescue NameError => e
  p e.message
end
begin
  p X.singleton_class.const_get(:R)
rescue NameError => e
  p e.message
end
p X.singleton_class.const_get(:String)
p X.const_get(:R)

class X
  p self.singleton_class.const_defined?(:R)
  p self.singleton_class.const_defined?(:R, false)
end
