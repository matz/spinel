class P
  def m = :p1
end
class D < P
  def early = (o rescue :noalias)
end
d = D.new
p d.early
class D
  alias o m
end
class E < P
  alias_method :o, :m
end
p d.early
