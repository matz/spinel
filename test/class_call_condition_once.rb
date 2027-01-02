# A call that answers a class, as a condition, runs once
class Found
  class Inner; end
end

def find
  puts "find"
  Found
end

def up(k)
  puts "up"
  k.superclass
end

if find then puts "yes" end
unless find then puts "no" end
p(find ? 1 : 2)
p !find
p((find && 3))
n = 0
n += 1 while n < 2 && find
p n

p(up(Found) ? 1 : 2)
p(up(BasicObject) ? 1 : 2)
p !up(BasicObject)

# ... and at the root of a constant path
p(find::Inner ? 1 : 2)
p !find::Inner
