# A constant in a pattern is its value's === of the subject, whatever it holds
module Lim
  RANGE = 3..6
end
class Even
  def ===(o) = o.is_a?(Integer) && o.even?
end
class Boom
  def ===(o) = raise("boom")
end
class Loud
  def self.===(o) = raise("loud")
end
class Five
  def ==(o) = o == 5
end
WORD = /b(.)/
HALF = 1.5..2.5
ALPHA = "a".."f"
TEN = ->(v) { v == 10 }
PAIR = [1, 2]
TABLE = {a: 1}
NOTHING = nil
YES = true
HUGE = 2**70
EVEN = Even.new
FIVE = Five.new
BOOM = Boom.new

def kind(x)
  case x
  in NOTHING then :nothing
  in YES then :yes
  in WORD then [:word, $1]
  in ALPHA then :alpha
  in PAIR then :pair
  in TABLE then :table
  in HUGE then :huge
  in FIVE then :five
  in HALF then :half
  in Lim::RANGE | TEN then :range_or_ten
  in EVEN then :even
  in [Lim::RANGE => a, WORD => b] then [a, b]
  in {k: EVEN => v} then [:k, v]
  in [*, EVEN => e, *] then [:found, e]
  else :other
  end
end

[nil, true, false, "abc", "c", "zz", [1, 2], {a: 1}, 2**70, 5, 2.0, 4, 10, 8, 9,
 [3, "xbz"], {k: 2}, {k: 3}, [1, 3, 8, 7], [1, 3]].each { |x| p kind(x) }

n = 7
p((n in Lim::RANGE), (n in EVEN))
s = "abc"
s => WORD
p $1
begin
  n => Lim::RANGE
rescue NoMatchingPatternError => e
  puts e.message
end

# an element's own === runs before a later element rules the Array out
[-> { case [1, 2]; in [BOOM, String] then 1; else 2; end },
 -> { case [1, 2]; in [7 | BOOM => q, String] then q; else 2; end },
 -> { case [1, 2]; in [^(BOOM), String] then 1; else 2; end },
 -> { case [1, 2]; in [BOOM, []] then 1; else 2; end },
 -> { case [1, 2]; in [[], BOOM] then 1; else 2; end },
 -> { case [1, 2]; in [Loud, []] then 1; else 2; end },
 -> { case [1, 2]; in [7 | Loud => q, []] then q; else 2; end },
 -> { case [1, 2]; in [String, BOOM] then 1; else 2; end }].each do |f|
  p f.call
rescue RuntimeError => e
  puts e.message
end

# subjects of another kind than the constant's value, held unboxed
def big(x) = x > 2
def int_or_nil(x) = x ? 5 : nil
RATIO = 3r
COMPLEX = Complex(1, 2)
x = 1
p(case x; in YES then 1; in WORD then 2; in RATIO then 3; else 4; end)
x = 5.5
p(case x; in ^(WORD) then 1; in WORD then 2; in COMPLEX then 3; else 4; end)
x = :abc
p(case x; in YES then 1; in WORD then $1; end)
x = big(1)
p(case x; in NOTHING then 1; in YES then 2; else 3; end)
x = 3r
p(case x; in RATIO then 1; else 2; end)
x = Complex(1, 2)
p(case x; in COMPLEX then 1; else 2; end)
x = int_or_nil(false)
p(case x; in RATIO then 1; in NOTHING then 2; end)

# a failed match asks each === once
class Once
  def ===(o) = (puts "asked"; false)
end
ONCE = Once.new
begin
  [1, 2] => [ONCE, 2]
rescue NoMatchingPatternError
  puts "no match"
end

# a Range of objects compares before a later element rules the Array out
class Ver
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(Ver) ? v <=> o.v : raise("cmp")
end
VERS = Ver.new(1)..Ver.new(3)
begin
  p(case [1, 2]; in [VERS, String] then 1; else 2; end)
rescue RuntimeError => e
  puts e.message
end

# a Proc a constant or a pin holds takes any kind of subject
module Pr
  TEXT = ->(v) { v.to_s == "3.0" }
end
THREE = ->(v) { v == 3 }
x = 3.0
p(case x; in THREE then 1; else 2; end)
p(case x; in Pr::TEXT then 1; else 2; end)
pr = ->(v) { v == "s" }
x = "s"
p(case x; in ^pr then 1; else 2; end)

# subjects of kinds with no native compare
BIG = 2**70
COUNT = 3
MIDNIGHT = Time.at(0)
x = 3r
p(case x; in BIG then 1; in ^(BIG) then 2; else 3; end)
x = Time.at(0)
p(case x; in PAIR then 1; in MIDNIGHT then 2; end)
x = {a: 1}
p(case x; in TEN then 1; in RATIO then 2; in TABLE then 3; end)
x = [1, 2]
p(case x; in COUNT then 1; in PAIR then 2; end)

# ... nor is the subject's own <=> or == asked again
class Asked
  include Comparable
  def <=>(o) = (puts "cmp"; 1)
  def ==(o) = (puts "eq"; false)
end
UP_TO = (..3)
begin
  [Asked.new] => [UP_TO]
rescue NoMatchingPatternError
  puts "no match"
end
begin
  [Asked.new] => [COUNT]
rescue NoMatchingPatternError
  puts "no match"
end
begin
  case Asked.new
  in COUNT if true then 1
  end
rescue NoMatchingPatternError
  puts "no match"
end
