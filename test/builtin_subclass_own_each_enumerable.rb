# A Hash or Array subclass with its own each: the methods the builtin has from
# Enumerable run that each, and those it defines itself walk its own elements.
class Log < Hash
  attr_accessor :walks
  def each
    super do |k, v|
      @walks += 1
      yield k, v
    end
  end
end

class SubLog < Log; end

begin
  h = SubLog.new
  h.walks = 0
  h[:a] = 1
  h[:b] = 2
  p h.map { |k, v| [v, k] }, h.walks
  p h.inject { |a, b| a + b }, h.walks
  p h.sum { |k, v| v }, h.walks
  p h.sort_by { |k, v| -v }, h.walks
  p h.each_slice(1).to_a, h.walks
  p h.first, h.walks > 8
  h.walks = 0
  p h.minmax, h.walks
  p h.minmax { |a, b| b[1] <=> a[1] }, h.walks
  h.walks = 0
  p h.select { |k, v| v > 1 }.length, h.to_a, h.each_pair { |k, v| v }.length, h.walks
end

class Fixed < Array
  def each
    yield 10
    yield 20
  end
end

f = Fixed.new
f << 1
p f.inject { |a, b| a + b }
p f.sort_by { |x| -x }
p f.map { |x| x }, f.sum, f.to_a.size

# an each alone is still no Enumerable
class Plain
  def each; yield 1; end
end
p((Plain.new.map { |x| x } rescue $!.class))

# minmax's block runs as the elements are yielded: it can end the walk, and
# two values yielded are one element
class Ends < Hash
  def each
    yield :b, 2
    yield :a, 1
    raise "tail"
  end
end
p Ends.new.minmax { break :done }
p((Ends.new.minmax { |a, b| a <=> b } rescue $!.message))
p((Ends.new.minmax { nil } rescue $!.message))
