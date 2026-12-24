class A; def m = "A"; end
class B < A
  def m = "B"
  def n = m
  remove_method :m
end
p B.new.m
p B.new.n
p B.new.respond_to?(:m)
p B.instance_methods(false).sort
class B
  def m = "B2"
end
p B.new.m
