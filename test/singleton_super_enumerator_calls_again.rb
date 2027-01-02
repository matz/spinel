# The Enumerator a `super` with no block answers, in an object's own method
# over Enumerable's, calls that method again when it is walked.
class C
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
end

o = C.new
def o.map
  puts "map"
  super
end
e = o.map
p e.class
p e.each { |x| x + 1 }
p e.with_index { |x, i| [x, i] }
p e.next, e.size

# a call ahead of the def is Enumerable's own
q = C.new
p q.select { |x| x > 1 }
def q.select
  puts "select"
  super
end
p q.select { |x| x > 2 }
p q.select.each { |x| x > 1 }

# `class << o`, a block handed on, an argument
r = C.new
class << r
  def group_by(&b)
    puts "group_by"
    super(&b)
  end
  def max_by(n = nil)
    puts "max_by"
    super
  end
end
p r.group_by.each { |x| x.odd? }
p r.max_by.each { |x| x }
p r.max_by(2).each { |x| x }

# by extend, in a loop: the first time round the object has none of them
module Late
  def map = (puts "Late#map"; super)
  def flat_map
    puts "Late#flat_map"
    super
  end
  def sort_by
    puts "Late#sort_by"
    super
  end
end
m = C.new
2.times do |i|
  m.extend(Late) if i == 1
  p m.map { |x| x + 1 }
  p m.flat_map { |x| [x, 0] }
  p m.sort_by { |x| -x }
end
p m.flat_map.each { |x| [x, x] }
p m.sort_by.each { |x| x }

# the class's own map, behind the object's
class D < C
  def map
    puts "D"
    super
  end
end
d = D.new
p d.map { |x| x }
def d.map
  puts "d"
  super
end
p d.map.each { |x| x }

# another object of the class keeps Enumerable's
p C.new.map.each { |x| x }
