# Array#fetch given a default and a block: the default runs as an argument, the block answers a miss
class Item
  attr_reader :n
  def initialize(n) = @n = n
end
def log(v) = (puts "arg #{v.inspect}"; v)
p [1, 2].fetch(5, 9) { |i| i * 10 }
p [1, 2].fetch(log(1), log(9)) { |i| i * 10 }
p [1, 2].fetch(log(5), log(9)) { |i| i * 10 }
p [1, 2].fetch(5, "s") { |i| i * 10 }
p [1, 2].fetch(5, 9) { |i| "none at #{i}" }
p [1.5].fetch(-7, 2.5) { |i| i * 0.5 }
p ["a"].fetch(5, "z") { |i| "b#{i}" }
p [:a].fetch(5, log(:z)) { :b }
p [1, "x"].fetch(log(5), log(9)) { |i| i * 10 }
p [1, "x"].fetch(1, log(9)) { |i| i * 10 }
p [[1], [2]].fetch(5, log([])) { |i| [i] }
p [Item.new(1)].fetch(5, log(nil)) { |i| Item.new(i) }.n
p [1, 2].fetch(5, 9) { |i| next i + 1 if i > 3; 0 }
p [1, 2].fetch(5, 9) { }
# a block handed in, or nil for none
pr = proc { |i| i * 10 }
no = nil
p [1, 2].fetch(5, log(9), &pr)
p [1, 2].fetch(1, log(9), &pr)
p [1, 2].fetch(5, log(9), &no)
p [1, "x"].fetch(5, log(9), &pr)
p [1, "x"].fetch(5, log(9), &no)
def pass(a, i, d, &b) = a.fetch(i, d, &b)
p pass([1, 2], 5, 9) { |i| i * 100 }
p pass([1, 2], 5, 9)
p pass(["a"], 5, "d") { |i| "e#{i}" }
begin
  [1, 2].fetch(5, 9) { |i| raise IndexError, "own #{i}" }
rescue IndexError => e
  puts e.message
end
