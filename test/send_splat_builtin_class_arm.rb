# A send by a run-time name whose splat may reach a builtin class (IO), a class
# of the program whose method takes a rest, or one whose method takes none. The
# rest's class keeps the splat whole, and the arm made for IO out of that call
# kept it too: the whole Array was handed over as the path, which did not compile.
class Own
  def readlines(*a) = ["own", a.size]
  def sqrt(*a) = a
end

class Path
  def initialize(path) = @path = path
  def readlines(chomp: false) = [@path, chomp]
end

def go(o, m, *args, &blk) = o.public_send(m, *args, &blk)
def pick(i) = [Own.new, IO, Path.new("x"), Math][i]

name = ARGV[0] || :readlines
p go(pick(0), name, 1)
p go(pick(0), name, 1, 2, 3)
p go(pick(2), name)
p go(pick(1), name, __FILE__).size > 20
p go(pick(1), name, __FILE__, 10).first
p go(pick(3), ARGV[0] || :sqrt, 9.0), go(pick(0), ARGV[0] || :sqrt, 9.0)
