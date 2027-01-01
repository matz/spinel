S = Struct.new(:a, :b)
s = S.new(1, 2)
def show(e)
  p e, e.size, e.next, e.with_index.to_a
end
show([1, 2].find(nil))
show([1, 2].detect(nil))
show(s.each)
show(s.each_pair)
show(s.each_with_index)
p [1, 2].find, [1, 2].detect
p [1, 2].find(nil) { |n| n.even? }
p S.new(3, 4).each_pair
p (1..3).find(nil)
p ({a: 1}).detect(nil)
p [1,2].each.find(nil)
