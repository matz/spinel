# Array#to_ary leaves its block unused, on a receiver only the run tells too
def conv(r, x) = r.to_ary(&x)
def size(r, x)
  a = r.to_ary(&x)
  a.size + 1
end
[proc { 1 }, nil, 5].each do |x|
  [nil, 3, { a: 1 }, [1, "a"], [1, 2]].each do |r|
    p((conv(r, x) rescue $!.class), (size(r, x) rescue $!.class))
  end
end
def pass(r, n, x) = r.send(n, *[], &x)
[proc { |*a| [1, a] }].each do |x|
  [nil, 3, { a: 1 }].each { |r| %i[flat_map to_a].each { |n| p((pass(r, n, x) rescue $!.class)) } }
end

# Class-valued &x uses Class#to_proc even when to_ary drops the block
class AsBlock
  @@calls = 0
  def self.to_proc
    @@calls += 1
    proc { 1 }
  end
  def self.calls = @@calls
end
class PrivBlock
  def self.to_proc = proc { 2 }
  private_class_method :to_proc
end
class BadBlock
  def self.to_proc = 42
end
[AsBlock, PrivBlock, BadBlock, String, nil].each { |x| p((conv([10, 20], x) rescue $!.class)) }
p AsBlock.calls

# Receiver is evaluated before &x's to_proc runs
class Rebind
  def initialize(&fn) = @fn = fn
  def to_proc = (@fn.call; proc { 1 })
end
r = [1]
x = Rebind.new { r = [2] }
[0].each do |_|
  r = "x" if _ < 0
  x = 5 if _ < 0
  p r.to_ary(&x), r
end
# Same local as both receiver and block argument
s = [3]
[0].each do |_|
  s = 5 if _ < 0
  p((s.to_ary(&s) rescue $!.class))
end
