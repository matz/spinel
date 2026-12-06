# A proc made in a method of a reopened Range reads that method's self,
# which Range's methods take by value, as an Integer's or a Float's.
class Range
  def to_proc = proc { |x| [:rng, x, first, self] }
  def stepper = proc { |x| x + size }
  def spanner = lambda { |k| (first..last * k) }
end
p (1..3).to_proc.call(5)
pr = (2..4).to_proc
p pr.call(1), pr.(2)
p (1..4).stepper.call(1)
p (1...4).stepper.call(1)
p (2..3).spanner.call(4)
