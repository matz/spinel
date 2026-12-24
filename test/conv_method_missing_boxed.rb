# A boxed object whose method_missing answers a conversion converts through it, as
# CRuby's rb_check_funcall calls method_missing: a respond_to_missing? of the
# program's answering false is no conversion, and with none a NoMethodError out of
# method_missing is no conversion either.
class M
  def method_missing(n, *a)
    case n
    when :to_int then 3
    when :to_str then "ms"
    when :to_f then 2.5
    when :to_hash then { m: 1 }
    when :to_r then Rational(1, 3)
    when :to_c then Complex(1, 2)
    else super
    end
  end
  def respond_to_missing?(n, p = false) = %i[to_int to_str to_f to_hash to_r to_c].include?(n) || super
end
class N
  def method_missing(n, *a) = n == :to_int ? 4 : super
end
class Q
  def method_missing(n, *a) = 5
  def respond_to_missing?(n, p = false) = false
end
def kw(**h) = h
def t(&) = yield
p Integer([M.new, 1][0])
p Float([M.new, 1][0])
p Rational([M.new, 1][0])
p Complex([M.new, 1][0])
p kw(**[M.new, 1][0])
p [1, 2, 3, 4][[M.new, 1][0]]
p "t" + [M.new, 1][0]
p Integer([N.new, 1][0])
p [1, 2, 3, 4, 5][[N.new, 1][0]]
t { "t" + [N.new, 1][0] } rescue p $!
t { Integer([Q.new, 1][0]) } rescue p $!
t { [1, 2][[Q.new, 1][0]] } rescue p $!

# a method_missing that answers no to_r leaves Rational() its to_int
class Ri
  def to_int = 6
  def method_missing(n, *a) = super
end
p Rational([Ri.new, 1][0], 2), Rational([Ri.new, 1][0])

# a subclass's respond_to_missing? answers for the method_missing it inherits
class Pm
  def method_missing(n, *a) = n == :to_int ? 2 : super
end
class Cm < Pm
  def respond_to_missing?(n, q = false) = false
end
[Pm.new, Cm.new].each do |o|
  p Integer(o)
rescue TypeError => e
  puts e.message
end

# without a respond_to_missing? Rational() asks to_int first, each argument in turn, and to_r only then
$rn = 6
class Ra
  def to_int = $rn
  def method_missing(n, *a) = n == :to_r ? 5r : super
end
class Rb
  def to_int
    $rn = 8
    2
  end
end
p Rational([Ra.new, 1][0], [Rb.new, 1][0])
$rn = 6
p Rational([Ra.new, 1][0])

# one that answers for to_r has it asked first
class Rc < Ra
  def respond_to_missing?(n, q = false) = n == :to_r || super
end
p Rational([Rc.new, 1][0], 2), Rational([Rc.new, 1][0])

# and one that does not leaves to_int first
class Rd < Ra
  def respond_to_missing?(n, q = false) = false
end
$rn = 6
p Rational([Rd.new, 1][0], [Rb.new, 1][0])

# a respond_to? of the program's own is what Rational() asks
class Rq
  def to_int = 7
  def method_missing(n, *a) = n == :to_r ? Rational(1, 3) : super
  def respond_to?(n, p = false) = n == :to_r || super
end
class Rr < Rq
  def respond_to_missing?(n, p = false) = n == :to_r && p
end
p Rational([Rq.new, 1][0]), Rational([Rr.new, 1][0], 2)

# to_int is called once where neither answers
class Rs
  def to_int
    puts "to_int"
    "no"
  end
  def method_missing(n, *a) = super
end
begin
  Rational([Rs.new, 1][0])
rescue TypeError => e
  puts e.message
end

# a method the program itself defines by a helper's kind of name is still listed
class Rt < Ra
  define_method(:"__mmc user") { 1 }
end
["__mmc user", "method_missing", "none"].each { |n| p Rt.method_defined?(n) }
