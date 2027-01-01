# Struct synthesized #each and member readers, and Enumerable #map on a class
# with no own #map, when another class reopens those names.
Pair = Struct.new(:a, :b)

class Reopener
  def each
    yield 1
  end

  def a
    "v1"
  end

  def map
    ["m1"]
  end
end

class Reopener
  def each
    yield 2
  end

  def a
    "v2"
  end

  def map
    ["m2"]
  end
end

class Seq
  include Enumerable

  def each
    yield 10
    yield 20
  end
end

p1 = Pair.new(3, 4)
out = []
p1.each { |v| out << v }
puts "pair=#{p1.a},#{p1.b} each=#{out.join(",")}"
puts "seq=#{Seq.new.map { |x| x + 1 }.join(",")}"
r = Reopener.new
puts "reopener=#{r.a} map=#{r.map.join(",")}"
