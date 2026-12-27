# A send by a sliced name on a builtin, a boxed and a class receiver.
def str(o, n) = o.public_send(n[2..])
p str("abc", "x_upcase"), str("abc", "x_length")
def int(o, n, a) = o.public_send(n[2..], a)
p int(7, "x_+", 2), int(7, "x_divmod", 2), int(7, "x_<", 2)
def ary(o, n) = o.public_send(n[2..])
p ary([3, 1], "x_sort"), ary([3, 1], "x_sum")

class A; def one = :a; end
class B; def one = :b; end
def any(o, n) = o.public_send(n[2..])
p any(A.new, "x_one"), any(B.new, "x_one"), any([1, 2], "x_size"), any("ab", "x_upcase"), any(4, "x_succ"), any(nil, "x_to_a")
begin
  any(A.new, "x_upcase")
rescue NoMethodError => e
  p e.message
end

class K
  def self.make = :made
  def self.go(n) = send(n[2..])
end
def cls(n) = K.public_send(n[2..])
p cls("x_make"), K.go("x_make")

# a name cut out of a Symbol, for a class with class methods and for ones with none
def cut(n) = (K.send(n[1..]) rescue $!.class)
def core(n) = (Integer.send(n[1..]) rescue $!.class)
def mod(n) = (Comparable.send(n[1..]) rescue $!.class)
p cut(:_make), cut(:_none), core(:_none), mod(:_none)

# an element of a table is one of the names it was filled with
class T
  H = { a: :one, b: "two" }
  L = [:one, "two"]
  def one = 1
  def two = 2
  def pick(k) = __send__(H[k])
  def nth(i) = __send__(L[i])
  def lit(s) = __send__(s["two"])
end
p T.new.pick(:a), T.new.pick(:b), T.new.nth(1), T.new.lit("x_two")

# a class below ::String, beside another String
module App
  class String; end
  class Name < ::String
    def index(*a) = [:own, *a]
  end
  class Low < Name; end
end
class Way
  def go_up = :up
  def go_on(*a) = a
end
def way(n) = Way.new.send(n[2..])
p way(App::Name.new("x_go_up")), Way.new.send(App::Low.new("x_go_on")[2..], 1)
list = ["b", 2]
p "abcb".index(*list), App::Low.new("abcb").index(*list)
