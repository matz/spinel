class Module
  def private_class_method(...) = super
end
class C; end
begin
  C.private_class_method(flag: 7)
rescue NoMethodError => e
  p e.args
end
begin
  C.private_class_method(:y, other: 2)
rescue NoMethodError => e
  p e.args
end
begin
  C.private_class_method(:z)
rescue NoMethodError => e
  p e.args
end
