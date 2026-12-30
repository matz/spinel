# fetch(*list) { } spreads the list and gives each count the block
class Own
  def fetch(*a) = [:own, a, yield(a.size)]
end
def many(n) = (1..n).to_a
def syms(n) = [:b, :c, :d].first(n)
def ary = [1]
def hash = { 1 => 2 }
def try
  p yield
rescue ArgumentError, IndexError => e
  puts e.message
end
[0, 1, 2, 3].each do |n|
  try { ary.fetch(*many(n)) { |i| i * 10 } }
  try { hash.fetch(*many(n)) { |k| k * 10 } }
  try { [1, "x"].fetch(*many(n)) { |i| "at #{i}" } }
  try { { a: 1 }.fetch(*syms(n)) { |k| [k] } }
end
try { ary.fetch(5, *many(1)) { |i| i * 10 } }
try { ary.fetch(*many(0), 5) { |i| i * 10 } }
[ary, hash, Own.new].each { |x| [1, 2].each { |n| try { x.fetch(*many(n)) { |i| i * 7 } } } }
def first_of(list, *at) = list.fetch(*at) { |i| break [:none, i] }
p first_of([1, 2], 0), first_of([1, 2], 7), first_of([1, 2], 7, 8)
total = 0
[1, 2].each { |n| ary.fetch(*many(n)) { |i| total += i } }
p total
