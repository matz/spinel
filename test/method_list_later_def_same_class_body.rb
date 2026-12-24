class A
  def a = 1
  p instance_methods(false).sort
  p method_defined?(:b)
  def b = 2
  p instance_methods(false).sort
  p method_defined?(:b)
end
