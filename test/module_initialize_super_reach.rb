# A module's `initialize` that supers, in a program that also sends a name it
# computes: the super runs in the classes that include the module, and another
# class's table of rows keeps its kind.
class Table
  attr_reader :rows
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
end
class Problem
  attr_reader :msg
  def initialize(msg) = @msg = msg
end
module Detail
  attr_reader :detail
  def initialize(msg, detail = nil)
    super(msg)
    @detail = detail
  end
end
class Failure < Problem
  include Detail
end
n = 3
p n.send(ARGV.empty? ? :+ : :-, 1)
maps = [1, 2].map { |i| [i, i * 2] }
t = Table.new(maps)
f = Failure.new("bad", 7)
p t[1], t[1][0] + 1, f.msg, f.detail
