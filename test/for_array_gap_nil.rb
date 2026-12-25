# `for x in a` gives nil for a gap in an Integer or Float Array, as `a.each` does
a = [1]
a[4] = 0
for x in a
  p x, x.nil?, x == nil, x ? :yes : :no, x.class
end
p x

f = [1.5]
f[2] = 0.0
for y in f
  p y, y.nil?
end
p y

class C
  def initialize
    @a = [1]
    @a[3] = 4
  end

  def go
    sum = 0
    for v in @a
      next if v.nil?
      break if v > 3
      sum += v
    end
    p sum, v
    for v in @a
      break if v.nil?
    end
    p v
  end

  def add
    t = 0
    for w in @a
      t += w + 1
    end
    t
  end
end
C.new.go
begin
  C.new.add
rescue NoMethodError => e
  puts e.message
end

b = [1, 2]
b << nil
for z in b
  p z
end

# the variable is written again: by a Range or a stepped one, an Array, a multiple
# assignment, a method's argument, and in a loop inside a block
a = [1]
a[2] = 3
for v in a
  p v
end
for v in 1..2
  p v
end
for v in (1..5).step(2)
  p v
end
for v, w in 4..5
  p v, w
end
for v, w in [[6, 7], [8]]
  p v, w
end
def walk(r)
  for v in r
    p v
  end
  b = [1]
  b[2] = 3
  for v in b
    p v
  end
end
walk([9, 10])
walk(11..12)
[1].each do
  b = [1]
  b[2] = 3
  for u in b
    p u
  end
  for u in 1..2
    p u
  end
end
