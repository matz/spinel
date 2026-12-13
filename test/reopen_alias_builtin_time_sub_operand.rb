class Operand; end
class Time
  alias sub_without -
  def -(o)
    return 42 if o.is_a?(Operand)
    sub_without([Operand.new, 2.0][0])
  end
end
xs = [Time.at(100), 1]
p(xs[0] - Operand.new)
begin
  p(xs[0] - 1)
rescue TypeError
  puts "TypeError"
end
