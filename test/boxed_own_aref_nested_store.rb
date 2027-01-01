# x[i][j] = v where x is boxed and answers [] by a method of its own: the
# store goes to the value that method answers, in every form of the store.
class Table
  def initialize(rows) = @rows = rows
  def [](i) = @rows[i]
end

# the read counts itself: it runs once per store, ahead of the key and value
class Counting
  def initialize(rows) = @rows = rows
  def [](i)
    $reads += 1
    @rows[i]
  end
end

# a subclass of a builtin with its own []
class OneBased < Array
  def [](i) = super(i - 1)
end
class Shifted < Hash
  def [](k) = super(k + 1)
end
class Registry
  ROWS = [[1, 2], [3, 4]]
  def self.[](i) = ROWS[i]
end
Pair = Struct.new(:a, :b) do
  def [](i) = super(1 - i)
end

def rows = [[1, 2], [3, 4], { "a" => 1, b: 2, 5 => 6 }, "hello".dup]

[Table.new(rows), rows].each do |x|
  xs = [x, 1, [[1]]]
  xs[0][1][1] = 8
  p xs[0][1]
  xs[0][1][1] += 2
  xs[0][1][4] ||= 5
  xs[0][1][0] &&= 9
  p xs[0][1]
  xs[0][1][0] = "s"
  p xs[0][1]
  xs[0][0][0, 1] = [7, 7]
  p xs[0][0]
  xs[0][0][0..1] = ["r"]
  p xs[0][0]
  xs[0][2]["a"] = 11
  xs[0][2][:b] += 10
  xs[0][2][5] = 13
  xs[0][2][nil] ||= 3
  p xs[0][2]
  xs[0][3][0] = "J"
  xs[0][3]["ell"] = "ull"
  xs[0][3][/o/] = "y"
  xs[0][3][0, 2] = "zz"
  p xs[0][3]
  xs[0][1][1], y = :m, 6
  p xs[0][1], y
  p((xs[0][1][1] = 3))
  begin
    xs[0][9][0] = 1
  rescue NoMethodError => e
    puts e.message
  end
end

one = OneBased.new
one << [1, 2] << [3, 4]
shifted = Shifted.new
shifted[1] = [1, 2]
shifted[2] = [3, 4]
[one, shifted, Registry, Pair.new([1, 2], [3, 4]), [[1, 2], [3, 4]]].each do |x|
  x[1][0] = 9
  x[1][1] += 5
  p x[1]
end
p one.to_a, Registry::ROWS

$reads = 0
xs = [Counting.new([[1, 2, 3, 4, 5, 6], [[0], "s", nil]]), [[1]]]
xs[0][0][$reads] = $reads
p xs[0][0]
xs[0][1][$reads - 1] = [$reads]
p xs[0][1]
xs[0][0][$reads] += $reads
p xs[0][0], $reads
xs[0][0][0, 2] = ["v#{$reads}"]
p xs[0][0], $reads

# a String that an Array of Strings holds keeps the store beside such a class
words = [["abc".dup, "def".dup], 5]
words[0][1][0] = "J"
words[0][1][1, 1] = "--"
p words[0]

def reads = [$reads]
$reads = 0
zs = [Counting.new([[0, "s"]]), 1]
zs[0][0][0, 1] = reads
zs[0][0][1] = reads
p zs[0][0], $reads
