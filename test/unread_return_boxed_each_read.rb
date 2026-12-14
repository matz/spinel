# A walk's value read over a receiver that is boxed but holds no
# Enumerator: Array|Hash, or program classes One and Two. Ruby throws the
# block's answers away, so note_it's value is read nowhere and it compiles
# as a void C function; the walk has no generator to feed, so its step
# runs as statements (its last call a void one, its tail an `if` too).
class Acc
  def initialize = (@n = [])
  def add(x) = (@n << x)
  def size = @n.size
end

$acc = Acc.new

def note_it(i)
  $acc.add(i) if i > 0
end

class One
  def each
    yield 1
    self
  end
end

class Two
  def each
    [2, 3].each { |x| yield x }
    self
  end
end

def walk(v) = v.each { |x| note_it(x) }
def walk_if(v) = v.each { |x| note_it(x) if x > 1 }
def bx(v) = [v, One.new].first

p walk(ARGV.size > 0 ? { 1 => 2 } : [1, 2, 3]).size
p walk_if(ARGV.size > 0 ? { 1 => 2 } : [1, 2, 3]).size
b = ARGV.size > 0 ? One.new : Two.new
p b.each { |x| note_it(x) }.class
p bx([4]).each { |x| note_it(x) if x > 0 }.class
p $acc.size
