# A builtin function or class method called with a count it refuses raises its ArgumentError where a `&` argument is there
# too: the count is the same with a block and without one. The operand runs, and one that is no block raises, first.
def e
  p yield
rescue SystemExit
  puts "exited"
rescue Exception => x
  puts "#{x.class}: #{x.message}"
end

blk = proc { 0 }
none = [nil, blk][ARGV.size]
bad = ARGV.size
def say(x) = (puts "say #{x}"; x)

e { Process.exit(1, 2, 3, &blk) }
e { exit(1, 2, &blk) }
e { abort("a", "b", &blk) }
e { Integer("1", 2, 3, &blk) }
e { Float("1", 2, &blk) }
e { String(1, 2, &blk) }
e { Array(1, 2, &blk) }
e { Rational(1, 2, 3, &blk) }
e { sleep(1, 2, &blk) }
e { srand(1, 2, &blk) }
e { Math.sqrt(1, 2, &blk) }
e { Math.hypot(1, &blk) }
e { File.basename("a", "b", "c", &blk) }
e { File.exist?("a", "b", &blk) }
e { Dir.pwd(1, &blk) }
e { Time.now(1, 2, &blk) }
e { Regexp.escape("a", "b", &blk) }
e { Integer.sqrt(4, 5, &blk) }
e { Random.rand(1, 2, &blk) }

# a value that may be nil
e { Process.exit(1, 2, &none) }
e { Math.sqrt(1, 2, &none) }
e { File.basename("a", "b", "c", &none) }

# one that is no block: refused before the count
e { Process.exit(1, 2, &bad) }
e { Math.sqrt(1, 2, &bad) }
e { sleep(1, 2, &"x") }

# a value of more than one type
any = [5, "s", nil, blk]
any.each { |v| e { Process.exit(1, 2, &v) } }
any.each { |v| e { p Math.sqrt(1, 2, &v) } }
any.each { |v| e { File.basename("a", "b", "c", &v); puts "no" } }
any.each { |v| e { [1].first(1, 2, &v) } }
def tail(v) = Integer("1", 2, 3, &v)
any.each { |v| e { tail(v) } }
e { Math.sqrt(say(1), say(2), &any[1]) }

# the operands run in their order
e { Math.sqrt(say(1), say(2), &(say(3); blk)) }
e { File.basename(say("a"), say("b"), say("c"), &say(4)) }

# a method of a value
e { [1].first(1, 2, &blk) }
e { "abc".upcase.center(&blk) }
e { { 1 => 2 }.key?(1, 2, &blk) }

# counts that a block changes, and right ones
e { [1, 2].fill(7, 0, 1, &none) }
e { [1, 2, 3].index(2, &none) }
e { { 1 => 2 }.fetch(1, &blk) }
e { { 1 => 2 }.fetch(5, &blk) }
e { File.basename("a/b", &blk) }
e { Math.sqrt(4, &none) }
e { Integer("12", 8, &blk) }
e { [3, 1].sum(1, &:succ) }

# the program's own function of a name
class Own
  def sleep(a, b) = [a, b, block_given?]
  def go(&b) = sleep(1, 2, &b)
end
e { Own.new.go(&blk) }
e { Own.new.go }
