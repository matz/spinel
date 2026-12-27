# A send whose name is an element of an Array of literal names takes those
# names as its arms, and an Integer's clamp with a Bignum or Rational
# bound answers the bound boxed.
p ["banana", "apple", "cherry"].public_send([:max_by, :itself][ARGV.size]) { |s| s.length }
class A < Array; end
a = A.new([1, 2, 3])
p a.send([:sum, :itself][ARGV.size]) { |e| a[e - 1] }
p(0b1101.public_send([:[], :itself][ARGV.size], 0..2))
%w[a b].__send__([:each, :itself][ARGV.size]) { |d| Dir.mkdir("/nonexistent-dir/#{d}") unless d.size < 9 }
S = Struct.new(:a, :b)
p S.new(1, 2).__send__([:filter_map, :itself][ARGV.size]) { |x| x }
p [3, 1, 2].send([:sort, :max, :min][ARGV.size + 1])
b = 2 ** 70
p 5.__send__((ARGV.empty? ? :clamp : :itself), 0, b)
p 5.clamp(0, b), 5.clamp(b, b + 1), 5.clamp(0, 3r), 5.clamp(7r, 9r)
x = 5.clamp(0, b)
p x + 1
