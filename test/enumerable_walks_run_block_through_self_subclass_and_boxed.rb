# The block forms of Enumerable that walk #each run the block as #each
# yields when called on self inside the class, on a subclass that inherits
# #each, on a class whose #each takes its block as a parameter or calls
# itself, on a class whose #each yields several values, and on a value of
# more than one type; break and raise in the block stop #each where it is.

class Pair
  include Enumerable
  def each
    puts "yield 3"
    yield 3
    puts "yield 1"
    yield 1
  end

  def inner
    p(min_by { |x| puts "block #{x}"; x })
    p(group_by { |x| puts "block #{x}"; x.odd? })
    p(sort_by { |x| puts "block #{x}"; x })
    p(sum { |x| puts "block #{x}"; x })
    p(inject(10) { |s, x| puts "block #{x}"; s + x })
    p(count { |x| puts "block #{x}"; x > 1 })
  end
end

class Sub < Pair
end

class Wrap
  include Enumerable
  def initialize(a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
end

class Tree
  include Enumerable
  def initialize(v, kids) = (@v = v; @kids = kids)
  def each(&b)
    puts "visit #{@v}"
    b.call(@v)
    @kids.each { |k| k.each(&b) }
  end
end

Pair.new.inner
s = Sub.new
p(s.sort_by { |x| puts "block #{x}"; -x })
p(s.min_by { |x| puts "block #{x}"; x })
p(s.sum { |x| puts "block #{x}"; x * 1.5 })
w = Wrap.new([5, 2, 9])
p(w.sort_by { |x| puts "w #{x}"; x })
p(w.each_with_object([]) { |x, a| a << x * 2 })
p(w.uniq { |x| x % 2 })
p(w.to_h { |x| [x, x.to_s] })
p(w.min { |a, b| b <=> a })
p(w.max { |a, b| b <=> a })
t = Tree.new(1, [Tree.new(2, []), Tree.new(3, [Tree.new(4, [])])])
p(t.inject(0) { |s, x| puts "add #{x}"; s + x })
p(t.min_by { |x| puts "key #{x}"; -x })
p(t.each_entry { |x| puts "entry #{x}" }.class)
p(t.zip([:a, :b]) { |x| p x })
begin
  Pair.new.sort_by { |x| raise "stop at #{x}" }
rescue => e
  puts e.message
end
r = Pair.new.sum { |x| break x * 100 }
p r
p(Pair.new.each_entry { |x| x }.class)
p(Pair.new.inject(:+) )
p(Pair.new.sum)
p(Pair.new.uniq)
p(Pair.new.min)
p [Pair.new, s, w, 4][0, 3].map { |e| e.sort_by { |x| x } }
p [Pair.new, s, w, 4][0, 3].map { |e| e.sum { |x| x } }
p [Pair.new, s, w, 4][0, 3].map { |e| e.select { |x| x > 2 } }
p [Pair.new, [7, 1]].map { |e| e.inject(1) { |a, x| a * x } }
p [Pair.new, [7, 1]].map { |e| e.uniq { |x| x > 2 } }
p [Pair.new, [7, 1]].map { |e| e.min { |a, b| a <=> b } }
p [Pair.new, {a: 1}].map { |e| e.to_h { |x| [x, 1] } }

class Duo
  include Enumerable
  def each
    puts "yield 3 4"
    yield 3, 4
    puts "yield 1 2"
    yield 1, 2
  end
end
[Duo.new, [Duo.new, 1][0]].each do |d|
  p(d.inject(0) { |s, x| puts "inject #{x}"; s + x[0] })
  p(d.sum { |x| puts "sum #{x}"; x[1] })
  p(d.sort_by { |x| puts "sort_by #{x}"; x[0] })
  p(d.each_entry { |x| puts "entry #{x}" }.class)
  p(d.to_h { |k, v| puts "to_h #{k} #{v}"; [k, v] })
  p(d.uniq { |x| puts "uniq #{x}"; x })
  p(d.min { |a, b| puts "min #{a} #{b}"; a[0] <=> b[0] })
  p(d.max { |a, b| puts "max #{a} #{b}"; a[0] <=> b[0] })
  p(d.map { |x, y| puts "map #{x} #{y}"; x + y })
  p(d.select { |x| puts "select #{x}"; x[0] > 2 })
end
