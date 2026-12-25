# a program's `method_missing` still gets `const_get` on a value which is no class
class A; X = 1; end
class B; X = 2; end
class O
  def method_missing(n, *a) = [:mm, n, a]
end
p [O.new, A][ARGV.size].const_get(:X)
