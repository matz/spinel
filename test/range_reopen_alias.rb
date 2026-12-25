# an alias of a builtin Range method, called by the method that replaces it
class Range
  alias old_inc include?
  alias_method :old_teq, :===
  def include?(v) = old_inc(v)
  def ===(v) = old_teq(v)
end
p (1..4).include?(2), (1..4).include?(9)
p (1..4) === 2
p (1..4).old_inc(3)
case 3
when 1..5 then puts "in"
end
p [1, 9].map { (1..3).include?(_1) }
r = [(1..4), 1][0]
p r.include?(2), r.old_inc(7)
