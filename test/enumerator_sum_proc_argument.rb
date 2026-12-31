# sum(&callable) over an indexed walk hands the callable each [element, index] pair.
a = [4, 5, 6]
add = proc { |v, i| v + i }
p a.each_with_index.sum(&add)
p a.each_with_index.sum(1, &add)
start = 2.5
p a.each_with_index.sum(start, &add)
p a.each.with_index(1).sum(&add)
p a.each.with_index.sum(0.5, &add)
p a.map.with_index.sum(&add)
p a.each_with_index.sum(&:first)
p a.each_with_index.sum([], &:itself)

def pair_sum(pair) = pair.sum
p a.each_with_index.sum(&method(:pair_sum))

# a lambda takes the pair as its one argument
begin
  p a.each_with_index.sum(&lambda { |v, i| v + i })
rescue ArgumentError => e
  puts e.message
end
p a.each_with_index.sum(&lambda { |(v, i)| v * i })

# the start value is read once, before the callable runs
def said(x)
  puts "said #{x}"
  x
end
p a.each_with_index.sum(said(1), &proc { |v, i| puts "block #{v}"; v + i })

held = a.each_with_index
p held.sum(3, &add)
def total(list, &blk) = list.each_with_index.sum(&blk)
p total(a) { |v, i| v * i }
p total(a, &add)
# The receiver, the start value and the callable are all read ahead of the walk, in that order.
def vals = (puts "vals"; Enumerator.new { |y| puts "walk"; y << 1 })
def start = (puts "start"; 10)
def callable = (puts "callable"; proc { |v, i| v + i })
p vals.with_index.sum(start(), &callable)
p vals.with_index.sum(&callable)
s = 10
@s = 20
f = add
e = Enumerator.new { |y| s = @s = 100; f = proc { |v, i| 1000 }; y << 1 }
p e.with_index.sum(s, &f)
s = 10
@s = 20
p e.with_index.sum(@s, &add)
# Under &. neither is read where the receiver is nil.
def maybe(flag, &blk)
  e = flag ? [4, 5].each_with_index : nil
  e&.sum(start(), &blk)
end
p maybe(true) { |v, i| v * i }
p maybe(false) { |v, i| v * i }
def indexed(e, f) = e&.with_index&.sum(start(), &f)
p indexed([4].each, add)
p indexed(nil, add)
