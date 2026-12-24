# An Array operation converts an object operand whose to_ary may answer a value that is no Array.
def t
  p yield
rescue TypeError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end

class Two
  (def to_ary() = "x\0y".b) if ARGV.size > 99
  def to_ary = [7, 8]
end
ta = [3]
t { ta.send(:initialize_copy, Two.new); ta }
t { ta.concat(Two.new); ta }
t { ta.replace(Two.new); ta }
t { ta + Two.new }

class Either
  def to_ary = ARGV.empty? ? [7, 8] : "s"
end
class Str
  def to_ary = ARGV.empty? ? "s" : [1]
end
class None
  def to_ary = ARGV.empty? ? nil : [1]
end
t { [3] + Either.new }
t { [3, 7] - Either.new }
t { [3, 7] & Either.new }
t { [3, 7] | Either.new }
t { [3] <=> Either.new }
t { [3].union(Either.new) }
t { [3, 7].difference(Either.new) }
t { [3, 7].intersection(Either.new) }
t { a = [3]; a.replace(Either.new); a }
t { a = [3, :b]; a.replace(Either.new); a }
t { a = ["x"]; a.replace(Either.new); a }
t { a = []; a.replace(Either.new); a }
t { a = [3].freeze; a.replace(Either.new); a }
t { [3] + Str.new }
t { [3] <=> Str.new }
t { a = [3]; a.replace(Str.new); a }
t { [3] <=> None.new }

# the operand known only at run time
def pick(v) = [v, 1][0]
t { a = [3]; a.replace(pick(Either.new)); a }
t { a = [3, :b]; a.replace(pick(Either.new)); a }
t { a = [3, :b]; a.replace(pick(Str.new)); a }
t { a = [3].freeze; a.replace(pick(Either.new)); a }
t { [3] <=> pick(Either.new) }
t { [3] <=> pick(Str.new) }
t { [3] <=> pick(None.new) }
t { [3] <=> pick(5) }

# the operand is converted once, and after the frozen check
class Told
  def initialize(v) = @v = v
  def to_ary; puts "to_ary"; @v; end
end
t { [3] <=> Told.new(nil) }
t { [3] <=> Told.new([4]) }
t { [3] <=> pick(Told.new(nil)) }
t { a = [3].freeze; a.replace(Told.new("s")); a }
t { [3].freeze.replace(Told.new("s")) }
t { a = [3]; a.replace(Told.new("s")); a }
t { a = [3]; [a.replace(Told.new([7, "x"])), a] }
