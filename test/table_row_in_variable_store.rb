# A row of a nested Array of numbers, kept in an instance, class or global
# variable or a constant, or answered by a method, and stored into from there.
class Grid
  attr_reader :last
  def initialize
    @rows = [[1, 2], [3]]
    @cur = @rows[0]
    @last = @rows.last
    @picked = nil
  end
  def add(x) = @cur << x
  def add_named(x)
    c = @cur
    c << x
  end
  def pick(i)
    @picked = @rows[i]
  end
  def add_picked(x) = @picked << x
  def show = p(@rows)
end
g = Grid.new
g.add("a")
g.add_named(:b)
g.last << nil
g.pick(1)
g.add_picked(2.5)
g.show
class Lazy
  def initialize = @rows = [[1, 2], [3]]
  def cur = @cur ||= @rows[0]
  def show = p(@rows)
end
l = Lazy.new
l.cur << "lazy"
l.show
class Base
  def initialize
    @rows = [[1.5], [2.5]]
    @cur = @rows[0]
  end
  def show = p(@rows)
end
class Sub < Base
  def add(x) = @cur << x
end
s = Sub.new
s.add("sub")
s.show
class Reader
  def initialize = @rows = [[1, 2], [3]]
  def at(i)
    return nil if i > 5
    @rows[i]
  end
  def show = p(@rows)
end
r = Reader.new
r.at(0) << "at"
q = r.at(1)
q << :q
r.show
p r.at(9)
class Shared
  @@rows = [[1, 2], [3]]
  @@cur = nil
  def self.add(x)
    @@cur = @@rows[1]
    @@cur << x
  end
  def self.show = p(@@rows)
end
Shared.add("shared")
Shared.show
table = [[1, 2], [3]]
$row = table[0]
$row << "global"
ROW = table[1]
ROW << "const"
p table
# stores of the row's own kind
class Same
  def initialize
    @rows = [[1, 2], [3]]
    @cur = @rows[0]
  end
  def add(x) = @cur << x
  def at(i) = @rows[i]
  def show = p(@rows, @rows[0].sum)
end
k = Same.new
k.add(4)
k.at(0) << 5
k.show
