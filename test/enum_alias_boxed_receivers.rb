# Calls of an alias of a builtin Enumerable method on values whose class only the run time knows, inside each other.
module Enumerable
  alias collect2 map
  alias pairs zip
  alias fold inject
end
v = [[1, 2], 3..4, [5, 6].each]
w = [[3, 4], 7..8]
p v[ARGV.size].pairs(w[ARGV.size])
p v[ARGV.size].pairs(w[ARGV.size].collect2 { |x| x * 10 })
p v[ARGV.size + 1].fold(w[ARGV.size + 1].fold(0) { |a, b| a + b }) { |a, b| a + b }
p v[ARGV.size].collect2 { |x| w[ARGV.size].collect2 { |y| x * y } }
p v[ARGV.size + 1].collect2 { |x| x + 1 }.collect2 { |x| x.to_s }
sum = 0
v.each { |e| e.collect2 { |x| sum += x } }
p sum
def nest(v, n) = n == 0 ? v : v.collect2 { |x| nest([x, [x]][0..0], n - 1) }
p nest([1, 2], 2)
[v, nil, 7].each do |e|
  p e.collect2 { |x| x.class }
rescue NoMethodError => err
  puts err.message
end
