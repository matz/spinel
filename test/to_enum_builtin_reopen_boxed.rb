# to_enum by the literal name of a method the program gives a builtin class,
# on a value read out of a mixed Array: one that yields, one that does not.
class Array
  def none! = []

  def ends(n)
    yield first(n)
    yield last(n)
  end
end

class Integer
  def ends(n)
    yield self - n
    yield self + n
  end
end

vals = [[1, 2, 3], 10, "s"]
p vals[0].to_enum(:none!).to_a
p vals[0].to_enum(:ends, 2).to_a
p vals[1].enum_for(:ends, 2).to_a
begin
  vals[2].to_enum(:ends, 2).to_a
rescue NoMethodError => e
  puts e.message
end
a = [4, 5]
p a.to_enum(:ends, 1).with_index.to_a
