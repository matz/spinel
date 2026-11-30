# object_class:, array_class: and create_additions: build the program's own
# classes, as json's ParserOptions does: object_class.new then []= per pair,
# array_class.new then << per element, json_create for "json_class".
require "json"

class Bag
  def initialize
    @pairs = []
  end
  def []=(k, v)
    @pairs << "#{k}=#{v}"
  end
  def to_s = "Bag(#{@pairs.join(", ")})"
end
class List
  def initialize
    @items = []
  end
  def <<(v)
    @items << v
    self
  end
  def to_s = "List(#{@items.map(&:to_s).join(", ")})"
end
class Point
  attr_reader :x, :y
  def initialize(x, y)
    @x = x
    @y = y
  end
  def self.json_create(h) = new(h["x"], h["y"])
end
class NotCreatable
end

puts JSON.parse('{"a":1,"b":{"c":2}}', object_class: Bag)
puts JSON.parse('[1,[2,3]]', array_class: List)
puts JSON.parse('{"l":[1,{"k":true}]}', object_class: Bag, array_class: List)
p JSON.parse('{"x":1}', object_class: Hash)
p JSON.parse('[1]', array_class: Array)
pt = JSON.parse('{"json_class":"Point","x":3,"y":4}', create_additions: true)
puts "#{pt.class} #{pt.x} #{pt.y}"
pts = JSON.parse('[{"json_class":"Point","x":1,"y":2},{"json_class":"Point","x":5,"y":6}]', create_additions: true)
puts pts.map { |q| q.x + q.y }.inspect
p JSON.parse('{"json_class":"Point","x":3,"y":4}')
p JSON.parse('{"json_class":"NotCreatable","v":1}', create_additions: true)
p JSON.parse('{"json_class":"Point","x":3}', create_additions: false)
begin
  JSON.parse('{"json_class":"NoSuchClass"}', create_additions: true)
rescue ArgumentError => e
  puts e.message
end
begin
  JSON.parse('{}', create_additions: true, symbolize_names: true)
rescue ArgumentError => e
  puts e.message
end
