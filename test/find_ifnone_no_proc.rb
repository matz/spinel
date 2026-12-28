# find(x) calls x where nothing matched, whatever x is. On an Enumerator, or an
# object of a class with Enumerable, one that is no Proc raised
# NotImplementedError, a match or not.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each = @a.each { |x| yield x }
end
class Fallback
  def call = :called
end

def show(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end

show("Integer") { Bag.new(1, 2).find(42) { |e| false } }
show("Integer, a match") { Bag.new(1, 2).find(42) { |e| e == 2 } }
show("String") { Bag.new(1, 2).find("x") { |e| false } }
show("Symbol") { Bag.new(1, 2).detect(:x) { |e| false } }
show("false") { Bag.new(1, 2).find(false) { |e| false } }
show("nil") { Bag.new(1, 2).find(nil) { |e| false } }
show("object") { Bag.new(1, 2).find(Fallback.new) { |e| false } }
show("object, a match") { Bag.new(1, 2).find(Fallback.new) { |e| e > 1 } }
show("object, nil matches") { Bag.new(1, nil).find(Fallback.new) { |e| e.nil? } }
show("Method") { Bag.new(1).find(Fallback.new.method(:call)) { |e| false } }
show("lambda") { Bag.new(1).find(-> { :none }) { |e| false } }
show("element") { a = [42, Fallback.new, nil]; [Bag.new(1).find(a[1]) { |e| false }, Bag.new(1).find(a[2]) { |e| false }] }
show("element, Integer") { a = [42, "x"]; Bag.new(1).find(a[0]) { |e| false } }

show("Enumerator") { [1, 2].each.find(42) { |e| false } }
show("Enumerator, object") { [1, 2].each.find(Fallback.new) { |e| e > 5 } }
show("Enumerator, endless") { Enumerator.new { |y| n = 0; loop { y << (n += 1) } }.find(Fallback.new) { |e| e > 5 } }
show("Enumerator, a pair") { [3, 4].each_with_index.find(Fallback.new) { |x, i| i == 1 } }
show("Enumerator, a break") { [3, 4].each.find(Fallback.new) { |x| break x * 2 } }
