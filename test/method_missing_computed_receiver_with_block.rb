class A
  def method_missing(n, *a, &b) = "mm:#{n}:#{b ? b.call : 'noblk'}"
end
class B; def foo = "B.foo"; end
def get(i) = [A.new, B.new][i]
p get(0).foo { 1 }
p [A.new, B.new][0].foo { 2 }
