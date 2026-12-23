# dig of an Array, a Hash and an object of the program into each other
class Params
  def initialize(h) = @h = h
  def dig(*keys) = @h.dig(*keys)
end
class Any
  def respond_to_missing?(name, all) = name == :dig
  def method_missing(name, *args) = [name, args]
end
class Hidden
  private def dig(*keys) = keys
end
inner = Params.new({ b: [{ c: 1 }] })
p [inner].dig(0, :b, 0, :c)
p({ a: [inner] }.dig(:a, 0, :b, 0, :c))
p({ a: [1, [2, 3]] }.dig(:a, 1, -1))
p [[1, nil]].dig(0, 1, 2)
p [nil].dig(0, 1)
p [Any.new].dig(0, 1, 2)
p({ a: Any.new }.dig(:a, :z))
p [Hidden.new].dig(0, 7)
[[Object.new], [1], ["s"]].each do |a|
  a.dig(0, 1)
rescue TypeError => e
  puts e.message
end

# a value that has no dig
class Hidden
  def dig(*) = :dug
  def respond_to?(name, all = false) = false
end
Coord = Data.define(:x)
[1..2, Time.at(0), proc {}, 3r, 2i, String, Comparable, /x/, $stdin, Coord.new(1), Hidden.new].each do |v|
  [[v], { 0 => v }].each do |c|
    c.dig(0, 1)
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
