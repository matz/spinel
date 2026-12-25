# spinel: gc-stress
# An operator or slice on a value that may be an IO::Buffer runs its argument once.
class Trace
  attr_reader :log
  def initialize = @log = []
  def list(x)
    @log << x
    [x, x + 1]
  end
  def at(x)
    @log << x
    x
  end
end

def pass(list) = list.map { |v| v }
def pick(n) = [[1, 2], 6, "hello", IO::Buffer.for("\xaa\x55\x0f\xf0")][n]

t = Trace.new
p pick(0) | pass(t.list(2))
p pick(0) & pass(t.list(1))
p pick(1) ^ t.at(3)
p t.log

t = Trace.new
p pick(0).slice(t.at(0), t.at(1))
p pick(2).slice(t.at(1), t.at(3))
p pick(3).slice(t.at(1), t.at(2)).size
p t.log

# left to right: a plain read before an argument that writes it
i = 0
p pick(2).slice(i, (i += 2))
p i

# the rows the first call takes are gone for a second
rows = [3, 4]
take = ->(from) { from.shift(from.size) }
p pick(0) | pass(take.call(rows))
