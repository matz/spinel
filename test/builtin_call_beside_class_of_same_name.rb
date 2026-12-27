# a call of a builtin's name on a boxed value that no object of a program's
# class reaches is the builtin's; one that such an object may reach is the
# object's own, however it comes
class Table
  def initialize(*rows) = @rows = rows
  def select = [:table_select, *@rows.map { |r| yield r }]
  def sort_by = [:table_sort_by, yield(@rows[0])]
  def each_char = yield("T")
  def strip = :table_strip
  def size = -1
  def [](i) = [:table_at, i]
  def map = :table_map
  def start_with?(x) = x
end
n = ARGV.size

# values of the builtins alone, boxed
plain = [[3, 1, 2], "  abc ", { a: 1 }, :sym]
p plain[n].select { |x| x > 1 }, plain[n].sort_by { |x| -x }, plain[n].map { |x| x + 1 }
p plain[n + 1].strip, plain[n + 1].size, plain[n + 1].start_with?(" "), plain[n + 1][2]
plain[n + 1].each_char { |c| print c, "." }
puts
p plain[n + 2].select { |k, v| v == 1 }, plain[n + 2].size, plain[n + 2][:a], plain[n + 3].size

# an operand and a block of such a call are calls of their own
t = [Table.new(5, 6), 0][n]
p plain[n].map { |x| [x, t.size, t[x]] }, plain[n + 1].start_with?(t.strip.to_s)
p plain[n][t.size], [plain[n].size, t.size]

# an element beside builtin values
mixed = [Table.new(1, 2), [4, 5], "xy"]
mixed.each { |m| p m.size, m[0] }
p mixed.map { |m| m.size }, mixed[n].select { |x| x }, mixed[n + 1].select { |x| x > 4 }

# a block parameter, an instance variable, a Hash's value
def give(*a) = a.each { |x| yield x }
give(Table.new(7), [7, 8]) { |x| p x.sort_by { |y| -y } }
class Keeper
  attr_accessor :held
  def initialize(held) = @held = held
  def ask = @held.strip
end
k = Keeper.new(" s ")
p k.ask
k.held = Table.new
p k.ask
p({ a: "b ", b: Table.new }.map { |_, v| v.strip })

# a singleton method, and one a class opened again later gives
o = Object.new
def o.strip = :own_strip
p [o, " q "].map(&:strip), [o, " q "][n].strip
class Late; end
late = [Late.new, "zz"]
class Late
  def size = 77
end
p late.map { |x| x.size }, late[n].size

# a class value
class Lister
  def self.select = [:lister, yield(1)]
end
[Lister, [1, 2]].each { |x| p x.select { |v| v == 1 } }

# one with method_missing, a Struct, and a class below String
class Ghost
  def method_missing(name, *) = name == :strip ? :ghost : super
  def respond_to_missing?(*) = true
end
Pt = Struct.new(:x, :y)
class Str < String; end
p [Ghost.new, " g "].map { |x| x.strip }
p [Pt.new(1, 2), [9]].map { |x| [x.size, x[0]] }, [Pt.new(1, 2), [9]].map { |x| x.select { |v| v > 1 } }
p [Str.new(" u "), " g "].map { |x| x.strip }
begin
  [1, "a"][n].strip
rescue NoMethodError => e
  puts e.message
end
