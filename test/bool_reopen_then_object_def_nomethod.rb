class TrueClass; def only(a = 1) = a; end
p true.only(3)
class Object; def only(a = 1) = [a, :obj]; end
p false.only(3)
