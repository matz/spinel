# spinel: int64
# Hash#first, #first(n) and #take(n) read only the head of the insertion
# order, for every key and value kind.
h = {1=>2, 3=>4, 5=>6}
p h.first, h.first(0), h.first(2), h.first(10), h.take(1), h.take(5)
e = {}
p e.first, e.first(3), e.take(2)
s = {"a"=>"b", "c"=>"d"}
p s.first, s.first(1), s.take(3)
y = {a: 1, b: nil}
p y.first, y.first(2)
si = {"x"=>1, "y"=>nil}
p si.first(2), si.take(1)
m = {1=>"x", "k"=>:v, nil=>2.5}
p m.first, m.first(2), m.take(0)
h.delete(1)
h[1] = 9
p h.first, h.first(3)
n = 0
big = {}
2000.times { |i| big[i] = i * i }
2000.times { |i| n += big.first[1] + big.first(2).size + big.take(3).size; big.delete(i) }
p n, big.first, big.take(1)
begin
  h.first(-1)
rescue ArgumentError => ex
  p ex.message
end
begin
  h.take(-2)
rescue ArgumentError => ex
  p ex.message
end
