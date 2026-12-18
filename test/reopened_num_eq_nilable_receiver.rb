# A reopened Float#== or Integer#== on a receiver that may be nil: a nil
# receiver answers nil's own ==, and `!=` goes through the reopened ==
# for a number and through nil's for nil.
class Float
  def ==(o)
    puts "Float#== #{self} #{o.inspect}"
    true
  end
end
class Integer
  def ==(o)
    puts "Integer#== #{self} #{o.inspect}"
    o.nil? ? :none : false
  end
end
def pick(a, i) = [a, nil][i]
[0, 1].each do |i|
  x = pick(1.5, i)
  p(x == 2.5)
  p(x != 2.5)
  p(x == nil)
  p(x != nil)
  n = pick(3, i)
  p(n == 4)
  p(n != 4)
  p(n == nil)
  p(n != nil)
  p(pick(2.5, i) != 1.0)
end
y = 1.5
p(y != 2.5)
[0, 1].each do |i|
  f = i.zero? ? 1.5 : nil
  p(f == 2.5)
  p(f != 2.5)
  p(f == nil)
  p(f != nil)
  k = i.zero? ? 3 : nil
  p(k == 4)
  p(k != 4)
  p(k == nil)
  p(k != nil)
end
