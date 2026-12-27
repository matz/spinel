# Range#reverse_each with a block counts down from the end, whichever way the
# ends are written: a spelled nil, a Float end, a local. An end it cannot
# start from is a TypeError.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue TypeError, NotImplementedError, ArgumentError => e
  puts "#{n}: #{e.class} #{e.message}"
end
t(1) { (1.5..nil).reverse_each { } }
t(2) { (1.5..3).reverse_each { |x| p x } }
t(3) { (1..nil).reverse_each { } }
t(4) { (nil..3).reverse_each { |x| p x; break if x < 2 } }
t(5) { (nil..3.5).reverse_each { } }
t(6) { ("a".."c").reverse_each { |x| p x } }
t(7) { ("a"..nil).reverse_each { } }
t(8) { (nil.."c").reverse_each { } }
t(9) { (nil..nil).reverse_each { } }
t(10) { (1..3.5).reverse_each { |x| p x } }
r = ARGV.empty? ? (1.5..nil) : (1..2)
t(11) { r.reverse_each { } }
q = ARGV.empty? ? ("a"..nil) : (1..2)
t(12) { q.reverse_each { } }
t(13) { (:a..nil).reverse_each { } }
t(14) { (1..nil).reverse_each }

r = 1..4
p(r.reverse_each { |x| print x })
p(r.reverse_each { |x| break x * 2 })
p((nil..3).reverse_each { |x| break x })
p((nil...3).reverse_each { |x| next if x > 1; break x })
p((1...3.0).reverse_each { |x| print x })
n = 5
(nil..n).reverse_each { |x| print x; break if x < 3 }
puts
c = 0
(1..3).reverse_each { c += 1 }
p c
(1..3.5).reverse_each { c += 1 }
p c
[1, 2].each { |k| (nil..k).reverse_each { |x| print x; break if x < 0 } }
puts
p((3..1).reverse_each { |x| print x })
fs = []
(1..2.5).reverse_each { |x| fs << -> { x } }
p fs.map(&:call)
(1..3).reverse_each { |x| next if x == 2; print x }
puts
def f = (nil..9).reverse_each { |x| return x if x < 7 }
p f
