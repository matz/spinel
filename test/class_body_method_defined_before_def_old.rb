class D
  puts method_defined?(:foo)
  puts instance_methods(false).inspect
  def foo; end
  puts method_defined?(:foo)
end
