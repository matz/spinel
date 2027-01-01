# The `super` of a module's `initialize` hands a class above its own rows: the
# class's table holds what every caller hands it, whichever way the module came.
class Table
  attr_reader :rows
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
end
module Named
  attr_reader :name
  def initialize(rows, name)
    super(rows)
    @name = name
  end
end
class Strings < Table
  include Named
end
n = 3
p n.send(ARGV.empty? ? :+ : :-, 1)
a = Table.new([1, 2].map { |i| [i, i] })
b = Strings.new([["a"], ["b", "c"]], :words)
p a[1], b[1], b.name
b[0] << 4
p b.rows, a.rows

# through a module that includes the module
module Outer
  include Named
end
class Floats < Table
  include Outer
end
c = Floats.new([[0.5], [1.5]], :floats)
p c[1], c.name, a[0]
