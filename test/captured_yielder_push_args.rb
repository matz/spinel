# The same yielder is captured by a lambda and by a separate Fiber.
# Arity is checked after expanding the splat, before a push can suspend.
p Enumerator.new { |y|
  send_items = ->(items) { y.<<(*items) }
  [[], [1], [2, 3]].each do |items|
    begin
      send_items.call(items)
    rescue ArgumentError
      y << :bad
    end
  end
}.to_a

p Enumerator.new { |y|
  [[], [1, 2]].each do |items|
    f = Fiber.new do
      begin
        y.<<(*items)
      rescue ArgumentError
        :bad
      end
    end
    y << f.resume
  end
}.to_a

items = [[0]]
p Enumerator.new { |y|
  items.each { |y| (y).<<(*[1]) }
  y << :done
}.to_a
p items

# An unrelated reopening does not replace the generator inside a method.
class Enumerator
  def unrelated = nil
end

def generate(items)
  p Enumerator.new { |y| y.<<(*items) }.to_a
rescue ArgumentError
  p :bad
end

generate([1, 2])
generate([3])
