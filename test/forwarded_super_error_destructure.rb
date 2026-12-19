class Module
  def private_class_method((a, b))
    super
  end
end
class C; end
begin
  C.private_class_method([:a, :b, :c])
rescue NoMethodError => e
  p e.name, e.args
end
