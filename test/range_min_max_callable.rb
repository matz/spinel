# min and max of a Range with a block argument that is a Method, a Proc out of
# a Hash, or a block the caller may not have given.
def desc(x, y) = y <=> x
p (1..4).min(&method(:desc)), (1..4).max(&method(:desc))
p (1...4).min(&method(:desc)), (4..1).max(&method(:desc))

def low(r, &b) = r.min(&b)
def high(r, &b) = r.max(&b)
p low(1..5) { |x, y| x % 3 <=> y % 3 }, low(1..5)
p high(1..5) { |x, y| x % 3 <=> y % 3 }, high(1..5), high(5..1)

by = { up: proc { |a, b| a <=> b }, down: proc { |a, b| b <=> a } }
[1..4, 7..9].each { |r| p r.min(&by[:down]), r.max(&by[:up]), r.min(&by[:none]) }
p (1..3).min(&by[:down]), (1..3).max(&by[:down]), (1..3).min(&by[:none])
begin
  (1..).max(&method(:desc))
rescue RangeError => e
  puts e.message
end
