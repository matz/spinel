# json and csv loaded: the classes of a table keep the types their constructors have
require "json"
require "csv"

class Single
  def initialize(n = 5)
    @n = n
  end

  def run = @n + 1
end

class Scale
  def initialize(k = 1.5)
    @k = k
  end

  def run = @k * 2
end

benches = { "single" => Single, "scale" => Scale }
counts = {}
benches.each do |name, c|
  counts[name.to_sym] = c.new.run
end
p counts
puts JSON.generate({ "a" => [1, nil], "b" => counts })
p JSON.parse('{"a": [1, 2.5]}', symbolize_names: true)
p CSV.parse("x,y\n1,2\n", headers: true, header_converters: :symbol).map(&:to_h)
