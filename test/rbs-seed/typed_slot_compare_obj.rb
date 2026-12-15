# A user object whose class defines == (here through Comparable's <=>) looked
# up in a typed Array: CRuby calls the method against every element, which
# the boxed compare does (test/typed_array_user_eq_lookup.rb) -- but not a
# program's own Integer#==, which this one defines. Spinel refuses at compile
# time and names the case, rather than answer by a compare the program
# replaced. An object whose class compares nothing simply misses -- pinned by
# test/typed_slot_conversion.rb.
# spinel: rbs-seed-check
class Near
  include Comparable
  def <=>(other)
    1 <=> other
  end
end
class Integer
  def ==(other) = equal?(other)
end
p [1, 2, 3].count(Near.new)
