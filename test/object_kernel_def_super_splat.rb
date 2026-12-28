# A def of Object's with the name of one of Kernel's functions calls super
# with a list it spreads, or bare with a rest parameter: Kernel's function.
class Object
  def puts(*a) = super(*a.map { |x| "<#{x}>" })
  def print(*a)
    super("[", *a)
    super("]\n")
  end
  def format(f, *a) = "F" + super
  private def Integer(*a) = super(*a) + 1
  def raise(*a) = super
  def warn(*a)
    [1].each { super("w", *a) }
  end
end

class C
  def go = puts("in", 2)
  def self.go = puts("class")
end

puts 1, "x"
C.new.go
C.go
print 1, 2
puts format("%03d-%s", 7, :a)
puts Integer("4"), Integer("ff", 16)
begin
  raise ArgumentError, "mine"
rescue => e
  p e
end
$stderr = $stdout
warn "q"
