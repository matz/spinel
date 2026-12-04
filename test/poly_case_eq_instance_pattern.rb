# A pattern object whose class defines its own === answers a boxed match
# through that ===: any?/none? with a pattern, grep, and `when *patterns`.
class Odd
  def ===(x) = x.is_a?(Integer) && x.odd?
end

class Named
  def initialize(n) = @n = n
  def ===(x) = x.to_s == @n
end

class Picky
  def any?(*) = :picky
end

def any_of(v, pat) = v.any?(pat)
def none_of(v, pat) = v.none?(pat)

v = [[2, 3], Picky.new][ARGV.size]
p any_of(v, Odd.new), none_of(v, Odd.new)
w = [[2, 4], { a: 1 }][ARGV.size]
p any_of(w, Odd.new), none_of(w, Odd.new)

mixed = [1, "two", :three, 4.0, 5][0, 5 - ARGV.size]
p mixed.grep(Odd.new)
p mixed.grep(Named.new("two"))

pats = [Named.new("three"), Odd.new]
mixed.each do |x|
  case x
  when *pats then puts "#{x.inspect} matched"
  else puts "#{x.inspect} no"
  end
end

# an Array subclass's own === (its box carries the builtin Array's id)
class Pat < Array
  def ===(x) = include?(x) || x == 99
end
pat = Pat.new([1, 2])
p [1, 3, 99, 2].grep(pat)
p [[3, 99], 5][ARGV.size].any?(pat)
