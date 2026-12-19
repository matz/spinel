class Module
  def private_class_method(*) = super
end
class C; end
begin
  C.private_class_method(:a)
rescue NoMethodError => e
  p e.name, e.args
end
class Object
  def private_class_method(*n) = n
end
p C.private_class_method(:b)
