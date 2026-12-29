# p and putc answer the argument they were given, also when it is an instance
# variable that the stream's own write assigns.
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
