# Range#include? and #member? of (nil..nil) given a value that is not
# linear (no Numeric, no Time): CRuby's TypeError, where cover? and ===
# answer true. A bounded Integer Range answers false for such a value.
def chk
  yield
  puts "no error"
rescue TypeError => e
  puts e.message
end
chk { (nil..nil).include?("a") }
chk { (nil..nil).include?(:a) }
chk { (nil..nil).include?([]) }
chk { (nil..nil).member?(nil) }
chk { p((nil..nil).include?(1)) }
chk { p((nil..nil).member?(2.5)) }
chk { p((nil..nil).cover?("a")) }
chk { p((nil..nil) === "a") }
chk { p((1..5).include?("a")) }
chk { p((..5).include?("a")) }
chk { p((1..).include?(:a)) }
chk { p((1..3).include?(nil)) }
chk { p((1..3).member?([])) }

# a program of its own include? takes the builtin's other emitter
class Bag
  def include?(o) = o == :bag
end
p Bag.new.include?(:bag)
chk { (nil..nil).include?("b") }
chk { (nil..nil).include?([]) }
chk { p((nil..nil).include?(3)) }
chk { p((2..4).include?("x")) }
