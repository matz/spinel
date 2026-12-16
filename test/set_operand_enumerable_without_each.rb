# A Set operand that is an Enumerable with no each passes the enumerable check, as CRuby's does
# (it asks for each_entry), and raises NoMethodError for each when walked; one that is not
# enumerable still raises ArgumentError
class Bag
  include Enumerable
end
b = Bag.new
def t
  p yield
rescue NoMethodError, ArgumentError => e
  p [e.class, e.message]
end
t { Set.new(b) }
t { Set[1] | b }
t { Set[1].merge(b) }
t { Set[1].subtract(b) }
t { Set[1] & b }
t { Set[1] - b }
t { Set[1] ^ b }
t { Set.new(1) }
t { Set[1] | 1 }
t { Set.new([1, 2]) }
t { b.to_set }
