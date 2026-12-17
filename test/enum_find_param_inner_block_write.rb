# An Enumerable find block whose parameter an inner block may overwrite
# with an object of another class.
class Foo; end
class Items
  include Enumerable
  def each(&b) = [1, 2, 3].each(&b)
end
p Items.new.find { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.find { |i| ARGV.each { i = "s" }; i > 1 }
p Items.new.find { |i| ARGV.each { i = 2.5 }; i > 1 }
p Items.new.detect { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.find_index { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.any? { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.count { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.map { |i| ARGV.each { i = Foo.new }; i > 1 }
p Items.new.take_while { |i| ARGV.each { i = Foo.new }; i < 3 }
class Pairs
  include Enumerable
  def each(&b) = [[1, :a], [2, :b]].each(&b)
end
p Pairs.new.find { |n, s| ARGV.each { s = Foo.new }; s == :b }
e = [1, 2, 3].each
p e.find { |i| ARGV.each { i = "x" }; i > 1 }
p e.find { |i| i > 1 }
