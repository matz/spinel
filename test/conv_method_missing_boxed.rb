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
