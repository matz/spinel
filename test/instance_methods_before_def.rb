class C
  p instance_methods(false).include?(:z)
  def z = 1
end
