b = [1, 2, 3, 4]
class Array
  def slice(r) = "mine #{r}"
  def values_at(*r) = "mine_va"
end
p b.slice(0.5..2.5)
p b.values_at(1.5..2)
r = 0.5..1.5
p b.slice(r)
module M; def [](r) = "M#{r}"; end
class Array; prepend M; end
p b[r]
