# spinel: reject-unsupported: a prepended module's method of the name calls super
# No original class method body to select before the replacement.
module M
  def m = [:wrap, super]
end
class A
  def self.change = define_method(:m) { :new }
  prepend M
end
p (A.new.m rescue :none)
A.change
p A.new.m
