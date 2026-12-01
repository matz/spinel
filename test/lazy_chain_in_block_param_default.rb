# A lazy chain held in a local and forced in a block parameter's default,
# in a Proc, a Fiber and a Thread block.
lz = (1..Float::INFINITY).lazy.map { |i| i + 1 }
pr = proc { |x = lz.first(2)| x }
p pr.call
p pr.call(7)
p Fiber.new { |a = 0, b = lz.first(2)| [a, b] }.resume
p Thread.new(5) { |a, b = lz.first(2)| [a, b] }.join(5).value

# A chain whose block reads an instance variable, in an instance method
class Demo
  def run
    @k = 2
    lz = (1..3).lazy.map { |i| i * @k }
    [Thread.new(5) { |a, b = lz.first(2)| [a, b] }.join(5).value,
     Fiber.new { |a = 0, b = lz.first(2)| [a, b] }.resume,
     proc { |x = lz.first(2)| x }.call]
  end
end
p Demo.new.run
