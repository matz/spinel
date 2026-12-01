# A lazy chain held in a local and forced in a Thread or Fiber block.
lz = (1..Float::INFINITY).lazy.map { |i| i * 2 }
p Thread.new { lz.first(3) }.value
p Fiber.new { lz.first(2) }.resume

k = 3
tri = (1..Float::INFINITY).lazy.map { |i| i * k }
even = tri.select { |v| v.even? }
p Thread.new { even.first(2) }.value
p Thread.new { tri.first(2) + even.first(1) }.value

words = %w[a bb ccc].lazy.map { |w| w.upcase }
p Thread.new { words.to_a }.join(5).value

# A chain whose block reads an instance variable, in an instance method
class Demo
  def run
    @k = 2
    lz = (1..3).lazy.map { |i| i * @k }
    [Thread.new { lz.first(2) }.value, Fiber.new { lz.first(2) }.resume, proc { lz.first(2) }.call]
  end
end
p Demo.new.run

# A proc run by instance_eval or instance_exec: the chain's block keeps the
# self of the method that built it
class Box
  def initialize; @k = 10; end
end
class Maker
  def initialize; @k = 1; end
  def go
    lz = (1..2).lazy.map { |i| i * @k }
    pr = proc { lz.to_a }
    [Box.new.instance_eval(&pr), Box.new.instance_exec(&pr), pr.call]
  end
end
p Maker.new.go
