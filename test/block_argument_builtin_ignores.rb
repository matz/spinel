# A builtin's method that takes no block still evaluates and converts the & operand of its call
def make
  puts "make"
  proc { 1 }
end
def nilmake
  puts "nilmake"
  nil
end
p "a".upcase(&make)
p 1.+(2, &make)
p 1 .succ(&make)
p [1, 2].size(&make)
p :a.to_s(&nilmake)
p({ a: 1 }.length(&make))
p 1.5.floor(&make)
p nil.to_a(&make)
x = "b"
p x.dup(&make)
p "abc".index("b", &make)
p "abc".sub("b", "c", &make)
p [3, 1].first(1, &make)
p (1..3).size(&make)
begin
  "a".upcase(&5)
rescue TypeError => e
  p e.message
end
def bad = 5
begin
  "a".upcase(&bad)
rescue TypeError => e
  p e.message
end
"z".upcase(&make)
p Time.at(0).to_i(&make)
p Math.sqrt(4, &make)
class K
  def go(s) = s.upcase(&make2)
  def make2
    puts "make2 #{self.class}"
    nil
  end
end
p K.new.go("q")
s = nil
p s&.upcase(&make)
s = "t"
p s&.upcase(&make)
a = [1, 2]
a.push(3, &make)
p a
a.clear(&make)
p a
h = { a: 1 }
p h.key?(:a, &make)
h.store(:b, 2, &make)
p h
p "a,b".split(",", &nil)
b = [1, "x"][0]
p b.succ(&make)
p b.to_s(&make)
i = 0
while i < 2
  i.+(1, &make)
  i += 1
end
p [1, 2].map { |x| x.to_s(&make) }
x = "a".upcase(&(puts "e"; nil))
p x
p defined?("a".upcase(&make))
p "a" "b".upcase(&make) if "z".empty?(&make) || true
begin
  "a".center("x", &make)
rescue TypeError => e
  p e.message
end
begin
  nil.upcase(&make)
rescue NoMethodError => e
  p e.message
end
p "abc".freeze(&make).frozen?(&make)
p :a.<=>(:b, &make)
p 5.between?(1, 9, &make)
p Integer.sqrt(16, &make)
p Float("1.5", &make) rescue p $!.class
p Integer("12", &make)
puts "x", &make
p format("%d", 3, &make)
def puts2(&b) = puts("y", &b)
puts2(&make)
p String(5, &make), Array(nil, &make)
class Q
  def go = Integer("7", &make)
end
p Q.new.go
# (proc(&x) of a value that is known only at run time: a Hash converts, an Array does not)
def pick(i) = [nil, proc { 5 }, method(:puts), { a: 1 }, [1], 7][i]
6.times do |i|
  pr = proc(&pick(i))
  p pr.class
  p pr.call(:a) if i == 3
  "a".upcase(&pick(i))
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
