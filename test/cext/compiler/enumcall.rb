require_relative "enumcall"
items = [1, 2, 3]
slices = EnumCall.enumerate(items, :each_slice, 2)
items << 4
p slices.to_a
p EnumCall.enumerate("abc", :each_char).to_a
class Count
  def by(n, step)
    n.times { |i| yield(i * step) }
  end
end
p EnumCall.enumerate(Count.new, :by, 3, 4).to_a
source = EnumSource.new
e = source.each("kept")
GC.start
p e.to_a
begin
  p EnumCall.enumerate(items, 7).to_a
rescue TypeError => e
  p e.class
end
