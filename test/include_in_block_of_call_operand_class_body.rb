# An include in an iterator's block whose call is an argument or a receiver
# in a class body runs where the statement does.
module M; def kz = "kz"; end
module N; def kn = "kn"; end
module Q; def kq = "kq"; end
def id(v) = v
class C
  p([1].each { include M })
end
p C.new.kz
class D
  id([1].each { include N })
  def kn = super + "!"
end
p D.new.kn
class E
  x = [1].each { include Q }.size
  y = id([2].each { include M })
  p x, y
end
p E.new.kq, E.new.kz, E.include?(Q)
