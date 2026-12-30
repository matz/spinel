# Thread.new and Fiber.new given a method's own `&b`, in a method spliced into
# its caller too, and through a send of a name the run gives
class Fw
  def initialize(r) = @r = r
  def call(m, *a, &b) = @r.__send__(m, *a, &b)
end
def th(*a, &b) = Thread.new(*a, &b)
def fb(&b) = Fiber.new(&b)
def each2; yield 1; end
p th(1, 2) { |x, y| x + y }.value
p fb { |x| x + 1 }.resume(3)
begin; th(1); rescue ThreadError => e; p e.message; end
p Fw.new(Thread).call(ARGV[0] || :new, 4) { |x| x * 2 }.value
begin; Fw.new(Thread).call(ARGV[0] || :new, 4); rescue ThreadError; p 5; end
z = 3
p Fw.new([1]).call(ARGV[0] || :map) { |x| x + z }
work = proc { |x| x + 3 }
p Fw.new(Thread).call(ARGV[0] || :new, 4, &work).value
