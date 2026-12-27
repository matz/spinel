# A callable from a box or a Hash as the block of String#scan, and of the counters on a boxed value; nil is no block.
show = { it: proc { |z| p z }, pair: proc { |a, b| p [a, b] }, none: nil }
"ab".scan(/./, &show[:it])
"abcd".scan(/(.)(.)/, &show[:pair])
"abcd".scan(/../, &show[:pair])
p "aba".scan("a", &show[:it])
p "ab".scan(/./, &show[:none]), "ab".scan(/(.)/, &show[:none])
[show[:it], nil].each do |f|
  ["ab", :none].first(1).each { |x| p x.scan(/(.)/, &f) }
  x = [2, "a"][0]
  p x.times(&f).class, x.upto(3, &f).class, x.downto(1, &f).class
  y = [1.0, "a"][0]
  p y.step(2.0, 0.5, &f).class
end

# the callable is read once
$list = []
def list = (puts "list"; $list)
"ab".scan(/./, &list.method(:push))
p $list
x = [2, "a"][0]
x.times(&method(:p))
x.upto(3, &list.method(:push))
p $list
begin
  "abcd".scan(/(.)(.)/, &{ it: lambda { |a, b| p [a, b] } }[:it])
rescue ArgumentError => e
  puts e.message
end

# a block's keywords on a boxed String: no walk passes one
s = ["ab\nc", 1][0]
s.scan(/./) { |z, k: 5| p [z, k] }
s.scan(/(b)/) { |z, **o| p [z, o] }
s.each_char { |z, k: (z + "!")| p k }
s.each_line { |k: 5| p k }
s.each_byte { |z, y = 1, k: 5| p [z, y, k] }
begin
  s.each_char { |z, k:| p [z, k] }
rescue ArgumentError => e
  puts e.message
end
