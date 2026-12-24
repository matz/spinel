# for over a boxed value an instance of a class with its own each may be:
# the loop is that each's block and answers what that each answers, as
# CRuby's for calls each; an each that takes no block runs all the same
class Box
  def initialize(*v) = @v = v
  def each = @v.each { |x| x }
end
class Walk
  def initialize(*v) = @v = v
  def each
    @v.each { |x| yield x * 10 }
    :walked
  end
end
def first_big(o)
  for x in o
    p x
  end
end
first_big("", nil) if false
p first_big(Box.new(1, 2, 3))
p first_big(Walk.new(1, 2))
p first_big([4, 5])
p first_big(1..2)
def pairs(o)
  for k, v in o
    p [k, v]
  end
  p [k, v]
end
pairs("") if false
pairs({ a: 1, b: 2 })
pairs(Walk.new(3))
def find(o)
  for x in o
    break x if x > 15
  end
end
find("") if false
p find(Walk.new(1, 2, 3))
p find([1, 20])
begin
  first_big(nil)
rescue NoMethodError => e
  p e.message
end
r = [Box.new(7), [8]][ARGV.size].each { |x| p x }
p r
