# A computed send with too many arguments keeps the ArgumentError on a boxed
# receiver that has the name through Enumerable.
require "set"
class Walk
  include Enumerable
  def each = yield(1)
end
Row = Struct.new(:a)
def g(x, m, *a) = x.send(m, *a)
def boxed(x) = [x, 1.5, nil, "z"][0]
[Set[1], [1, 2].each, Row.new(1), Walk.new].each do |x|
  ["take", "drop"].each do |m|
    begin
      p g(boxed(x), m.to_sym, 1, 2)
    rescue ArgumentError => e
      puts "#{m} #{e.message}"
    end
  end
end
