# What each { } of an Enumerator answers: the value it was made from, as
# the each of that value does.
p [1, 2, 3].each.each { |x| x }
e = [1, 2, 3].each
p e.with_index { |x, i| i }
p [1, 2, 3].each_with_index.each { |x, i| }
p({ a: 1 }.each.each { })
p (1..3).each.each { }
p 4.times.each { }
p 1.upto(3).each { }
p 5.downto(3).each { }
p "ab".each_char.each { }

# an Enumerator of a method that answers by its block
p [3, 1].map.each { |x| x * 2 }
p [3, 1].select.each { |x| x > 1 }

# a method of Enumerable answers the Enumerator
p [1, 2, 3].each.each_entry { |x| x }.class
p [1, 2, 3].each.each_slice(2) { |s| s }.class
p [1, 2, 3].each.each_cons(2) { |s| s }.class

# an arithmetic sequence answers itself
seq = 1.step(5, 2)
p seq.each { }.equal?(seq)

# to_enum: each calls the method it names with the block
p [3, 1].to_enum.each { |x| x }
p [3, 1].enum_for(:each_with_index).each { |x, i| }
o = []
r = [3, 1].to_enum(:each_slice, 1).each { |s| o << s }
p o, r
o = []
r = "ab".to_enum(:each_char).each { |c| o << c }
p o, r
class W
  def initialize(a) = (@a = a)
  def each
    @a.each { |x| yield x }
    :mine
  end
end
p W.new([1]).to_enum.each { }
def kw(a, k: 1)
  yield a + k
  :kwdone
end
o = []
r = to_enum(:kw, 1, k: 5).each { |v| o << v }
p o, r
o = []
e = [1, 2].to_enum
e.each { |x| o << x }
p o, e.next, e.to_a

# each_char over a String with a NUL
o = []
"aé\0b".each_char { |c| o << c }
p o

# the name of nil, true and false in a conversion error
[nil, true, false, :s, 1].each do |v|
  begin
    {}.merge(v)
  rescue TypeError => e
    p e.message
  end
end
begin
  {}.update(nil)
rescue TypeError => e
  p e.message
end
