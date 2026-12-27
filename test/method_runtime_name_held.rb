# A Method captured by a run-time name and called where the capture is not in sight: returned from a method, kept in an
# instance variable, an Array or a Hash, or passed on. The name is also a builtin's here (Array#append, String#center),
# so a boxed receiver's capture may be either's.
class Row
  def initialize = @items = []
  def append(x) = "row #{x}"
  def center(w, pad = ".") = "center #{w} #{pad}"
  def insert(*xs) = "insert #{xs.inspect}"
  def size = 7
end

class Holder
  def initialize(m) = @m = m
  def run(*args) = @m.call(*args)
  def one(a) = @m.call(a)
end

def pick(x, name) = x.method(name)
def send_pick(x, name) = x.send(:method, name)
def apply(m, a) = m.call(a)

n = ARGV.size
things = [Row.new, [1, 2], "str"]
row = things[n]
arr = things[n + 1]
str = things[n + 2]

m = pick(row, (ARGV[0] || "append").to_sym)
p m.name, m.arity
p m.call(3)
p pick(row, (ARGV[0] || "center").to_sym).call(9)
p pick(row, (ARGV[0] || "center").to_sym).call(9, "-")
p pick(row, (ARGV[0] || "insert").to_sym).call(1, 2, 3)
p pick(row, (ARGV[0] || "size").to_sym).call
p pick(arr, (ARGV[0] || "append").to_sym).call(3, 4)
p pick(arr, (ARGV[0] || "insert").to_sym).call(1, :x)
p pick(str, (ARGV[0] || "center").to_sym).call(9, "*")
p pick(str, (ARGV[0] || "size").to_sym).call

p send_pick(row, (ARGV[0] || "append").to_sym).call(4)
p Holder.new(pick(row, (ARGV[0] || "append").to_sym)).one(5)
p Holder.new(pick(row, (ARGV[0] || "center").to_sym)).run(6, "=")
p [pick(row, (ARGV[0] || "append").to_sym)][0].call(7)
h = {a: pick(row, (ARGV[0] || "append").to_sym)}
p h[:a].call(8)
p apply(pick(row, (ARGV[0] || "append").to_sym), 9)
p [1, 2].map(&pick(row, (ARGV[0] || "append").to_sym))

begin
  pick(row, (ARGV[0] || "append").to_sym).call
rescue ArgumentError => e
  puts e.message
end
begin
  pick(row, (ARGV[0] || "size").to_sym).call(1)
rescue ArgumentError => e
  puts e.message
end
