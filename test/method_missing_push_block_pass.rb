# A method_missing that hands its arguments and its &b on to an Integer
# Array (`@items.__send__(m, *a, &b)`) spreads the splat into push, append
# and unshift, with a block given or not.
class Wrapper
  def initialize(items) = @items = items
  def method_missing(m, *a, &b) = @items.__send__(m, *a, &b)
  def respond_to_missing?(m, include_private) = @items.respond_to?(m, include_private)
  def items = @items
end

w = Wrapper.new([1, 2])
w.push(3)
w.push(4, 5)
w.append(6) { }
w.unshift(0)
p w.items
p w.size
p w.map { |x| x * 2 }
