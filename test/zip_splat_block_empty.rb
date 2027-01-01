# spinel: gc-stress
# recv.zip(*a) { }: with a empty, any value but an Array gives the block each
# member itself, and an Array gives it [member]
class Pair
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

def show(e, *a) = e.zip(*a) { |x| p x }
[1..2, "a".."b", { k: 1 }, [5, 6].each, Pair.new, [7, 8]].each do |v|
  show(v)
  show(v, [3])
  show(v, [3], [4, 5])
end

def ranged(r, *a) = r.zip(*a) { |x| p x }
ranged(1..2)
ranged(1..2, [3])

def walked(e, *a) = e.zip(*a) { |x| p x }
walked([1, 2].each)
walked([1, 2].each, [3, 4])

def own(e, *a) = e.zip(*a) { |x| p x }
own(Pair.new)
own(Pair.new, [3])

# a break out of an Enumerator's walk
def left(e, *a) = e.zip(*a) { |x| break x }
p left([1, 2].each), left([1, 2].each, [3, 4]), left([1, 2].each, [3], [4]), left([].each)

def past(e, *a) = e.zip(*a) { |x| break x if x.is_a?(Array) ? x[0] > 3 : x > 3 }
counting = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p past(counting), past(counting, [1, 2])

def first_of(e, *a)
  e.zip(*a) { |x| return x }
  :none
end
p first_of(1..2), first_of(1..2, [5]), first_of([].each)

# a return leaves the walk as a break does
def passed(e, *a)
  e.zip(*a) { |x, y| return [x, y] if x > 3 }
  :none
end
p passed(counting), passed(counting, [1, 2]), passed([1].each, [2])

# nil answers itself and runs no argument
def maybe(e, *a) = e&.zip(*a) { |x| p x }
p maybe(nil), maybe(1..2), maybe(1..2, [3])

# the receiver runs before the arguments, and each once
def source = (puts "source"; 1..2)
def others = (puts "others"; [])
source.zip(*others) { |x| p x }

# captures, a block in a block, and other forms of the block
procs = []
keep = ->(e, a) { e.zip(*a) { |x| procs << -> { x } } }
keep.call(1..2, [])
keep.call(1..2, [[4]])
p procs.map(&:call)

def nested(e, *a)
  e.zip(*a) { |x| e.zip(*a) { |y| p [x, y] } }
end
nested(1..2)

def numbered(e, *a) = e.zip(*a) { p _1 }
numbered(1..2)
numbered(1..2, [3])

def spread(e, *a) = e.zip(*a) { |x, y| p [x, y] }
spread([[1, 2]].each)
spread([[1, 2]].each, [3])
