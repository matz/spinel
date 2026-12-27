# spinel: int64
# A proc or lambda whose value is typed Bignum gives a nil back as nil
pr = ->(x) { x }
p pr.(2**70)
n = pr.([1].index(7))
p n, n.nil?, n.to_s, n.inspect, n || 5, "#{n}|", n == nil, n.class
p [n, pr.call(2**70 + 1)]
h = { k: pr.([].first) }
p h
begin
  p n + 1
rescue NoMethodError => e
  puts e.message
end
m = lambda { |a, b = nil| b }
p m.(1, 2**70), m.(1), m.(1, [1].index(9))

# the conversions and comparisons of the nil result are nil's
h = ->(x) { x }
h.(2**70)
n = h.([1].index(7))
p n.to_i, n.to_i + 1, n.to_r, n.rationalize, n.to_f, n.to_s, n.to_a, n.inspect
p n & true, n | 1, n == 0, n != 0, n.equal?(nil), n.nil?, !n
