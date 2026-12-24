# A Range of an object and an end whose class only the run time knows, or of
# another class, is a Range of objects.
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = other.is_a?(Ver) ? n <=> other.n : nil
  def succ = self.class.new(n + 1)
  def +(k) = self.class.new(n + k)
  def to_s = "#{self.class}#{n}"
  def inspect = "#<#{self}>"
end

class Pre < Ver
end

class Lone
  def initialize(n) = @n = n
end

def try(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

a = Pre.new(1)
v = Ver.new(4)
try("to_a") { (a..a + 2).to_a }
try("exclusive") { (a...a + 2).to_a }
try("include?") { (a..a + 2).include?(a + 1) }
try("cover?") { (a..a + 2).cover?(a + 3) }
try("===") { (a..a + 2) === Pre.new(3) }
try("map") { (a..a + 2).map(&:to_s) }
try("step") { (a..a + 4).step(2).map(&:to_s) }
try("ends") { r = (a..a + 2); [r.begin, r.end, r.min, r.max, r.count] }
try("held") { r = a + 1..v; [r, r.to_a] }
try("two classes") { (a..v).to_a }
try("backward") { (v..a).to_a }
try("each") { s = []; (a..a + 2).each { |x| s << x.n }; s }
try("case") { case a + 1 when a..a + 2 then :in else :out end }
try("clamp") { v.clamp(a, a + 1) }
lone = Lone.new(1)
[a + 1, 5, "x"].each do |x|
  try("end #{x.inspect}") { (a..x).to_a }
end
try("no <=>") { (lone..v) && :made }
[nil].each { |x| try("endless") { (a..x).first(2) } }
