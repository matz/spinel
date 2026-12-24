class C
  def a = 1
  p public_method_defined?(:a)
  p public_instance_methods(false)
  private :a
  p public_method_defined?(:a)
end
