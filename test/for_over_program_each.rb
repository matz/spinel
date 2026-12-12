# `for x in obj` over an object whose class defines #each runs the body as
# each value is yielded, as `obj.each { |x| ... }` does: a `break` stops
# #each, and the loop's value is what #each answers. The loop variable and
# the locals the body writes are the enclosing scope's.

class Box
  def initialize(*v) = @v = v

  def each
    @v.each do |x|
      puts "yield #{x}"
      yield x
    end
    :done
  end
end

class Pairs
  def each
    yield 1, 2
    yield [3, 4]
    yield 5
    :pairs
  end
end

r = for b in Box.new(1, 2)
  puts "body #{b}"
end
p r, b

v = for b in Box.new(1, 2, 3)
  break b * 10 if b == 2
end
p v, b

r = for e in Box.new
  k = 1
end
p r, e, k

s = 0
for b in Box.new(4, 5, 6)
  next if b == 5
  s += b
  last = b
end
p s, last

for a in Pairs.new
  p a
end
w = for a, c in Pairs.new
  p [a, c]
end
p w
for $g, @h in Pairs.new
  p [$g, @h]
end

def first_big(o)
  for x in o
    return x if x > 1
  end
  :none
end
p first_big(Box.new(1, 2, 3))
