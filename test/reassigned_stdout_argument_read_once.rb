# p and putc answer the argument they were given, and read it once, also when
# the write of the object in $stdout assigns the variable it came from.
class Own
  def initialize = @x = "a"
  def write(*) = (@x = "b"; 1)
  def go
    $stdout = self
    one = p(@x)
    @x = "a"
    two = p(@x, @x)
    @x = "a"
    char = putc(@x)
    $stdout = STDOUT
    p one, two, char, @x
  end
end
Own.new.go

class Missing
  def initialize = @x = 65
  def method_missing(*) = (@x = 66; 1)
  def respond_to_missing?(*) = true
  def go
    $stdout = self
    one = p(@x)
    @x = 65
    char = putc(@x)
    $stdout = STDOUT
    p one, char, @x
  end
end
Missing.new.go

# A local that a block the write runs assigns
class Calls
  def initialize(blk) = @blk = blk
  def method_missing(*) = (@blk.call; 1)
  def respond_to_missing?(*) = true
end
class CallsWrite
  def initialize(blk) = @blk = blk
  def write(*) = (@blk.call; 1)
end
[Calls, CallsWrite].each do |k|
  x = 65
  $stdout = k.new(-> { x += 1 })
  one = p(x)
  two = p(x, x)
  char = putc(x)
  $stdout = STDOUT
  p one, two, char, x
end

# A constant that const_missing answers is read once
class Holder
  def self.const_missing(name) = ($reads = $reads.to_i + 1)
end
[Calls.new(-> {}), CallsWrite.new(-> {})].each do |o|
  $stdout = o
  one = p(Holder::Gone)
  Holder::Gone.display
  char = putc(Holder::Gone)
  $stdout = STDOUT
  p one, char, $reads
end

# ... also where $stdout holds an IO, and the write is not the program's
class Holder
  def self.show
    Later.display
    Holder::Later.display
    $stdout.puts
    p Later
    putc Later
    $stdout.puts
  end
end
$reads = 64
Holder.show
