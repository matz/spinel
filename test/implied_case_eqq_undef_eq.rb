# A `when` value whose class has no === runs Kernel#===, which matches the
# same object before it calls ==: an undefined == raises only for another
# object, and an aliased === is called even for the same object.

class M
  undef_method :==
end

#: (M, M) -> Symbol
def t(a, b) = (case a; when b then :hit; else :no; end)

m = M.new
p(case m; when m then :hit; else :no; end)
p t(m, m)
begin
  p t(M.new, m)
rescue NoMethodError => e
  p e.name
end
begin
  p(case 1; when m then :hit; else :no; end)
rescue NoMethodError => e
  p e.message
end

class A
  def f(x) = false
  alias === f
end
a = A.new
p(case a; when a then :hit; else :no; end)
#: (A, A) -> Symbol
def u(x, y) = (case x; when y then :hit; else :no; end)
p u(a, a)
