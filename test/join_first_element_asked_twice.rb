# Array#join asks the first element that is no String for to_str, drops the
# answer and starts over with that element, so it asks it twice. The elements
# of a nested array are asked once.
class Forwards
  def initialize = @n = 0
  def method_missing(n, *a) = n == :to_str ? "v#{@n += 1}" : super
  def respond_to_missing?(n, all = false) = n == :to_str
end
class Defines
  def initialize = @n = 0
  def to_str = "d#{@n += 1}"
end

[Forwards, Defines].each do |c|
  p [c.new].join, [1, c.new].join, [c.new, 1].join, [nil, c.new].join
  p ["a", "b", c.new, c.new].join("-"), [c.new, c.new] * ","
  p [[c.new]].join, ["a", [c.new, c.new]].join("-"), [:a, [c.new]].join
  x = c.new
  p [x].join, [x].join, [x, x].join(" ")
end

# A first answer that is no String raises, and one that empties the array
# leaves nothing of the element to join
class Wrong
  def to_str = 1
end
begin
  [Wrong.new].join
rescue TypeError => e
  puts e.message
end
class Empties
  def initialize(list) = @list = list
  def to_str = (@list.clear; "gone")
end
list = []
list << Empties.new(list)
p list.join(",")

# the separator is a buffer that the first element's to_str changes
class Alters
  def initialize(sep, how) = (@sep, @how = sep, how)
  def to_str
    case @how
    when :grow then @sep.replace("X" * 1000) if @sep.size == 100
    when :clear then @sep.clear
    end
    "x"
  end
end
[:grow, :clear].each do |how|
  sep = String.new
  100.times { sep << "," }
  joined = [Alters.new(sep, how), "z", "w"].join(sep)
  p joined.size, joined[0, 8], joined[-4..]
end
