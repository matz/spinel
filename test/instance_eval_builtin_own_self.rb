# A builtin's own instance_eval yields with the self of the block's method.
class Integer; def instance_eval; yield 5; end; end
def f(o); o.tag; end
class A; def tag; :a; end; end
class M
  def tag; "m"; end
  def go; 1.instance_eval { |x| f(self) }; end
end
p M.new.go
p f(A.new)
