# json, csv and stringio loaded, and an options Hash given to json: a class the program only names to build it is none json's own
# `decimal_class.new(v)` may build, so its constructor keeps its types. The `f.to_proc` json sends a boxed value to is
# by a name the program spells, and none of these makes or removes a method, loads a file or is stringio's
# `native_share "new"`, which only the compiler reads.
require "json"
require "csv"
require "stringio"

class Coded
  attr_reader :data, :size
  def initialize(data, size = 0)
    @data = data
    @size = size
  end

  def total = @data.sum + @size
end

class Cell
  def initialize(alive) = @alive = alive
  def to_s = @alive ? "#" : "."
end

def code(s)
  out = []
  s.each_byte { |b| out << b }
  Coded.new(out, s.size)
end

p code("abc").total
puts [1, 0].map { |a| Cell.new(a == 1).to_s }.join
names = {}
%w[a b].each { |k| names[k.to_sym] = k }
puts JSON.generate({ "a" => [1, nil], "b" => names }, { as_json: ->(v, _) { v.to_s } })
p JSON.parse('{"a": [1, 2.5]}', symbolize_names: true)
p CSV.parse("x,y\n1,2\n", headers: true, header_converters: :symbol).map(&:to_h)
puts StringIO.new("one\ntwo\n").each_line.map(&:chomp).join("+")
