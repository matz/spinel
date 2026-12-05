# one?(pattern, &b) with the method's own block forwarded answers the builtin
# one? (the pattern wins, as in any?/all?/none?), on an Array or a Hash, where
# a method_missing elsewhere forwards a block too.
class Slot
  def initialize(i) = @i = i
  def method_missing(symbol, *args, &block) = @i.public_send(symbol, *args, &block)
end

def one_of(v, a, &b) = v.one?(a, &b)
def one_by(v, &b) = v.one?(&b)

p one_of([[1, :a], { b: 2 }][ARGV.size], Integer)
p one_of([[1, 2], { b: 2 }][ARGV.size], Integer)
p one_of([{ b: 2 }, [1]][ARGV.size], Array) { |x| false }
p one_by([[1, 2, 3], { b: 2 }][ARGV.size]) { |x| x == 2 }
p Slot.new([1, 2]).one?(Integer)
