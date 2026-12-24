class C
  x = C.new
  p x.respond_to?(:m1)
  p C.method_defined?(:m1)
  p C.instance_methods(false)
  def m1 = 1
  p x.respond_to?(:m1)
end
