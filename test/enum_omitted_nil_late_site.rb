# tally(h), max_by(n), min_by(n), find(ifnone) and cycle(n) called with
# their optional argument on a receiver whose type comes late (an ivar, a
# chain of methods, a held name's send): the argument is passed, and the
# arm that takes it stays.
class C
  def initialize(a) = @a = a
  def tal(h) = @a.tally(h)
  def top(n) = @a.max_by(n) { |x| x }
  def low(n) = @a.min_by(n) { |x| x }
  def pick(f) = @a.find(f) { |x| x > 10 }
end

def mk1 = mk2
def mk2 = [5, 7, 5]

h = {}
p C.new([1, 1, 2]).tal(h), h
p C.new([1, 3, 2]).top(2)
p C.new([1, 3, 2]).low(2)
p C.new([1, 3, 2]).pick(-> { :none })
g = {}
mk1.tally(g)
p g
p mk1.max_by(2) { |x| x }
n = 0
mk1.cycle(2) { n += 1 }
p n
