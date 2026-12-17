# `when E::RE` in a case read as a value, where another class has a constant
# of the same name: the arm tests the value, as the statement form does.
class E
  RE = /a/
  N = 1
  F = 1.5
  S = "x"
  Y = :sym
  R = (1..3)
  A = [1, 2]
  P = ->(v) { v == 9 }
  def own(x) = case x when RE then :own when V::RE then :v else :none end
end

class V
  RE = /b/
  N = 2
  F = 2.5
  S = "y"
  Y = :other
  R = (7..8)
  A = [3, 4]
  P = ->(v) { v == 10 }
end

def re(x) = case x when E::RE then :e when V::RE then :v else :none end
def int(x) = case x when E::N then :e when V::N then :v else :none end
def float(x) = case x when E::F then :e when V::F then :v else :none end
def str(x) = case x when E::S then :e when V::S then :v else :none end
def sym(x) = case x when E::Y then :e when V::Y then :v else :none end
def range(x) = case x when E::R then :e when V::R then :v else :none end
def array(x) = case x when E::A then :e when V::A then :v else :none end
def proc_of(x) = case x when E::P then :e when V::P then :v else :none end
def mixed(x) = case x when E::RE, V::N then :e when V::Y, E::S then :v else :none end

p [re("a"), re("b"), re("c")]
p [int(1), int(2), int(3)]
p [float(1.5), float(2.5), float(3.5)]
p [str("x"), str("y"), str("z")]
p [sym(:sym), sym(:other), sym(:z)]
p [range(2), range(7), range(9)]
p [array([1, 2]), array([3, 4]), array([5])]
p [proc_of(9), proc_of(10), proc_of(11)]
p ["a", 2, :other, "x", nil].map { |x| mixed(x) }
p [E.new.own("a"), E.new.own("b"), E.new.own("c")]

# the statement form
def stmt(x)
  case x
  when E::S
    puts "e"
  when V::S
    puts "v"
  else
    puts "none"
  end
  nil
end
stmt("x")
stmt("y")
stmt("z")

# a class of the same name in two modules is still a class test
module M1; class K; end; end
module M2; class K; end; K2 = K; end
def klass(x) = case x when M1::K then :m1 when M2::K2 then :m2 else :none end
p [klass(M1::K.new), klass(M2::K.new), klass(1)]
