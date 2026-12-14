class List < Array; end
def convert(value) = value.to_a
def as_ary(value) = value.to_ary

list = List[1, "a"]
plain = [1, "a"]
copy = convert(list)
p copy.class, copy.equal?(list), copy
p convert(plain).equal?(plain), as_ary(list).equal?(list)
copy << :added
p list, copy
class Bag
  def to_a = [:custom]
end
p convert(Bag.new)
