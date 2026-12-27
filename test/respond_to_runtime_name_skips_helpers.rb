# respond_to? of a name read at run time, through a SimpleDelegator's
# method_missing: the compiler's own helper names are no method of any value,
# and the program's names answer as before.
require "delegate"

class C
  def m0(a) = [:c, a]
  def tally_of(xs) = xs.tally
  def pairs(xs) = xs.each_with_object([]) { |x, acc| acc << [x, x] }
end

class W < SimpleDelegator; end

w = W.new(C.new)
p w.m0(1)
p w.tally_of([1, 1, 2])
p w.pairs([3])
names = %w[m0 tally_of pairs nope __enum_tally__send __enum_each_with_object__send __int_gcd__0]
names.each { |n| p [n, w.respond_to?(n), C.new.respond_to?(n), 5.respond_to?(n), [1].respond_to?(n)] }
p [1, 2].sum.gcd(4)
begin
  w.nope
rescue NoMethodError => e
  p e.name
end
