# each { |pair| } over a Hash of run-time type goes on to the next entry when
# the block deletes the one it was given
def walk(h)
  s = []
  h.each { |x| s << x; h.delete(x[0]); false }
  p s, h
end
walk({a: 1, b: 2, c: 3})
walk({"a" => 1, 2 => :b, c: 3})
walk({1 => 2, 3 => 4, 5 => 6})
h = [{a: 1, b: 2, c: 3}, 5][0]
s = []
h.each { |x| s << x; h.delete(x[0]) }
p s, h
h = {a: 1, b: 2, c: 3}
h = {1 => 2} if s.empty?
h = {"k" => 2} if s.empty?
s = []
h.each { |k, v| s << k; h.delete(k) }
p s, h
def mk(k) = [{a: 1, b: 2, c: 3}, {"a" => 1, "b" => "x"}, {1 => 2, 3 => 4}, [7, 8, 9], {1.5 => nil, nil => 2, [1] => 3}][k]
5.times do |k|
  h = mk(k)
  s = []
  h.each { |x| s << x }
  p s
  s = []
  h.each { |x| s << x; h.clear }
  p s, h
  h = mk(k)
  s = []
  h.each { |x| next if s.size == 1; s << x; h.delete(x.is_a?(Array) ? x[0] : x) }
  p s, h
  h = mk(k)
  p h.find { |x| h.delete(x.is_a?(Array) ? x[0] : x); false }, h
end
h = mk(0)
s = []
h.each_pair { |x| s << x; h.delete(:b); h.delete(:c) }
p s, h
h = mk(0)
s = []
h.each { |x| s << x; h[:c] = 9; h.delete(:b) }
p s
begin
  h.each { |x| h[:new] = 1 }
rescue => e
  p e.class, e.message
end
def two(e) = e.each { |x| p x }
two([1, 2].each_with_index)
two({a: 1}.each)
two(1..3)
p({q: 1, r: 2}.each { |x| break x })
def y(h) = h.each { |x| yield x }
y(mk(0)) { |a, b| p [a, b] }
y(mk(0)) { |a| p a }
