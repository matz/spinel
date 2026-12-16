# A program's <=> called on a boxed receiver answers what the method
# returns, whatever its class, as a call of it does.
class Sym
  def <=>(o) = :cmp
end
class Str
  def <=>(o) = "less"
end
class Flt
  def <=>(o) = 0.5
end
class Nl
  def <=>(o) = nil
end
class Big
  def <=>(o) = 7
end
[Sym.new, Str.new, Flt.new, Nl.new, Big.new, nil, 3].each { |x| p(x <=> 1) }
class Num
  def coerce(o) = [Sym.new, o]
end
v = [1, "a"].first
p(v <=> Num.new)
p([Sym.new, 2].map { |x| x <=> 2 })
