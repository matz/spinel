# A Struct subclass that defines each: Struct's own methods read the members,
# and the methods of Enumerable alone go through that each.
class Opts < Struct.new(:a, :b)
  def each
    yield :custom
  end
end

s = Opts.new(1, 2)
p s.to_a, s.values, s.deconstruct, s.size, s.length, s.members
p s.select { |v| v == 1 }, s.filter { |v| v == 2 }
p s.to_h, s.to_h { |k, v| [k.to_s, v * 2] }
p s.values_at(0, 1), s.dig(:a), s[:b], s[0]
p s == Opts.new(1, 2), s.eql?(Opts.new(1, 2)), s.hash == Opts.new(1, 2).hash
p s.map { |v| v }, s.first, s.include?(:custom), s.count, s.min_by { |v| v.to_s }
p s.entries, s.sort_by { |v| v.to_s }, s.reject { |v| true }, s.each_with_index.to_a
p s.inspect

class Kw < Struct.new(:x, :y, keyword_init: true)
  def each
    yield :only
  end
end
k = Kw.new(x: 1, y: 2)
p k.to_a, k.to_h, k.select(&:odd?), k.map { |v| v }

# A Data that includes Enumerable: Enumerable#to_h comes before Data#to_h.
D1 = Data.define(:a, :b)
class D2 < D1
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
d = D2.new(1, 2)
begin
  p d.to_h
rescue TypeError => e
  p e.class
end
p d.to_a, d.map { |v| v * 2 }, d.select { |v| v == 1 }, d.members

# A Struct subclass that includes Enumerable again keeps Struct's own to_h.
class S2 < Struct.new(:a, :b)
  include Enumerable
  def each
    yield :x
  end
end
p S2.new(1, 2).to_h, S2.new(1, 2).to_a
