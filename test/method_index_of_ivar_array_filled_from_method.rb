# Array#[] and Array#[]= as Method objects of an instance variable's Array
# that a method fills from its Integer parameter: under
# --int-overflow=promote the Array is boxed, as Array#push's Method takes it.
@a = [0] * 4
def put(i, x) = @a[i] = x
get = @a.method(:[])
set = @a.method(:[]=)
put(1, 7)
p get.call(1), get.call(9), get.call(-1), get.call(0..1), get.call(1, 2)
p set.call(0, 5), @a
p set.call(6, 1), @a
p set.call(4..5, 8), @a
p get.arity, set.arity, get.owner, set.name
held = [get, set, 1]
p held[0].call(0), held[0][1], held[0][1, 2], held[0].(0..1)
p held[1].call(2, 3), @a
held[1][3, 4]
p @a
p [0, 2].map(&get)
p get.to_proc.call(1), set.to_proc.call(0, 9), @a

def try
  yield
rescue ArgumentError, TypeError, IndexError => e
  [e.class, e.message]
end
p try { held[0].call }, try { held[1].call(1) }
p try { held[0].call("x") }, try { held[1].call(-20, 1) }

# the memory map of an emulator: a table of Methods called with []
class Cpu
  def initialize
    @ram = [0] * 8
    @store = [nil] * 16
    @fetch = [nil] * 16
    @ram.fill(0xff)
    map(0..7, @ram, @ram.method(:[]=))
    map(8..15, method(:peek), method(:poke))
  end

  def map(range, peek, poke)
    range.each { |a| @fetch[a] = peek; @store[a] = poke }
  end

  def peek(a) = @ram[a % 8]
  def poke(a, v) = @ram[a % 8] = v
  def store(a, v) = @store[a][a, v]
  def fetch(a) = @fetch[a][a]
end
cpu = Cpu.new
cpu.store(1, 3)
cpu.store(10, 4)
p cpu.fetch(1), cpu.fetch(9), cpu.fetch(2), cpu.fetch(3)
