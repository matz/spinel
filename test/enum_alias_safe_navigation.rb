# `&.` with an alias of a builtin Enumerable method: nil for a nil receiver, whose call evaluates no argument.
module Enumerable
  alias collect2 map
  alias fold inject
end
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
def arg(x)
  puts "arg #{x}"
  x
end
def blk
  puts "blk"
  proc { |x| [x] }
end
def go(v) = v&.collect2 { |x| [x] }

v = [nil, [1]][ARGV.size]
p v&.collect2 { |x| [x] }
p v&.collect2
p((v&.send(:collect2) { |x| [x] }))
p((v&.public_send(:collect2) { |x| [x] }))
p v&.fold(arg(1)) { |a, b| a + b }
p v&.collect2(&blk)
p v&.collect2 { |x| x }&.collect2 { |x| x }
p go([1]), go(nil), go(3..4), go(Bag.new)
[[5], nil, 1..2, Bag.new, 7].each do |e|
  p e&.collect2 { |x| x + 1 }
  p e&.fold(arg(10)) { |a, b| a + b }
rescue NoMethodError => err
  puts err.message
end
w = [[1, 2], nil][ARGV.size]
p w&.collect2(&blk)
p w&.fold(arg(1)) { |a, b| a + b }
begin
  v.collect2 { |x| x }
rescue NoMethodError => err
  puts err.message
end
# (the arguments run ahead of the NoMethodError)
begin
  [7, nil][ARGV.size].fold(arg(1)) { |a, b| a + b }
rescue NoMethodError => err
  puts err.message
end
begin
  [7, nil][ARGV.size]&.collect2(&blk)
rescue NoMethodError => err
  puts err.message
end
