# Enumerator#feed on an Enumerator held where another kind of value may be
# (a local that may be nil, an Array element) feeds it as on a typed one
e = [1, 2].each
e = nil if ARGV.size > 99
e.feed(:x)
p :ok

m = [1, 2, 3].map
m = nil if ARGV.size > 99
p m.next
m.feed(10)
p m.next
m.feed(20)
p m.next

w = [[1, 2].each, 1][0]
w.next
w.feed(:a)
begin
  w.feed(:b)
rescue TypeError => x
  p x.message
end

n = [1].each
n = nil if ARGV.size < 99
begin
  n.feed(1)
rescue NoMethodError => x
  p x.message
end
