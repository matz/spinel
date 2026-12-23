#   spinel: x.rb:5: Module#remove_method is not supported by AOT compilation: methods are resolved statically and compiled to direct C calls, so there is no runtime method table to remove an entry from (s
#   spinel: 1 refusal, nothing written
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
