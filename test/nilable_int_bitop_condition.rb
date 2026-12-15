# & | ^ on a variable whose Integer may be nil, used as a test: NilClass
# answers them (nil & a is false, nil | a and nil ^ a are whether a is true).
def pick(s, ch) = s.index(ch)
x = pick("abc", "z")
y = pick("abc", "b")
puts "and" if x & 1
puts "y-and" if y & 1
puts((x & 1) ? "t" : "f")
puts "or" if x | 1
puts "xor" if x ^ 1
puts "not" unless x & 3
puts "both" if (x & 1) && y
puts "either" if (x & 1) || y
puts "neg" if !(x & 1)
puts "orn" if x | nil
n = 0
n += 1 while (x & 1) && n < 3
p n
p((y & 1), (y | 4), (y ^ 1))
class Flags
  def initialize(s) = @at = s.index("q")
  def low? = (@at & 1) ? true : false
  def any?(m) = @at | m ? "set" : "unset"
  def odd_or(v)
    if @at ^ v
      "yes"
    else
      "no"
    end
  end
  def none? = !(@at & 3)
end
miss = Flags.new("abc")
hit = Flags.new("aq")
p miss.low?, hit.low?, miss.any?(nil), miss.any?(2), hit.any?(2)
p miss.odd_or(false), miss.odd_or(1), hit.odd_or(1), miss.none?, hit.none?
calls = 0
bump = -> { calls += 1; 4 }
puts "ran" unless x & bump.call
puts "ran2" if x | bump.call
p calls
z = pick("abc", "c")
puts "z" if z & 2
puts "z0" unless (z & 1) == 0
