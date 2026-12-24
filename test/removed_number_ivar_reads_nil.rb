# After remove_instance_variable, an Integer or Float ivar reads nil, through
# its attr_reader too.
class Cell
  attr_reader :count, :rate

  def initialize
    @count = 1
    @rate = 1.5
  end

  def clear = remove_instance_variable(:@count)
  def clear_rate = remove_instance_variable(:@rate)
  def fill = (@count = 8)
  def direct = @count
end

class Wide < Cell
  def twice = @count.nil? ? :none : @count * 2
end

[Cell.new, Wide.new].each do |c|
  p c.count, c.rate
  p c.clear, c.clear_rate
  p c.count, c.rate, c.direct
  p c.send(:count), c.instance_variable_get(:@rate)
  p c.count.nil?, c.count.to_s, c.count || 7
  p defined?(c.count), c.instance_variable_defined?(:@count)
  c.fill
  p c.count, c.direct
end

w = Wide.new
p w.twice
w.clear
p w.twice

boxed = [Cell.new, "x"].first
boxed.clear
p boxed.count, boxed.rate
