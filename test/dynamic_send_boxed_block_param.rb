# A send of a run-time name to a value picked out of an Array that holds a block's parameter: the parameter's class is
# not known yet when the send's names are listed, so the names of every class the program has are among them.
class Bag
  def initialize(e) = @items = e
  def drop_while(&blk) = @items.drop_while(&blk)
  def size = @items.size
  def width(n) = @items.size * n
end
class Box
  def initialize(e) = @e = e
  def drop_while(&blk) = @e.drop_while(&blk)
  def size = 0
  def width(n) = n
end

objs = [Bag.new([1, "two", 3]), Box.new([4, 5])]
names = %w[size drop_while].map { |s| s + "" }
objs.each do |it|
  names.each { |n| p [it, 2.5][0].public_send(n.to_sym) { |x| x == 1 } }
end
objs.each { |o| p [o, 2.5][0].public_send(("si" + "ze").to_sym) }
objs.each { |o| p [2.5, o].last.send("si" + "ze") }
objs.each { |o| p [o, 2.5].first.__send__("wid" + "th", 3) }
objs.each_with_index { |o, i| p (i < 5 ? o : 2.5).public_send("si" + "ze") }
objs.map { |o| [1.5, o][1] }.each { |o| p o.public_send("si" + "ze") }
objs.each do |o|
  [2.5].each { |f| p [o, f][0].public_send("si" + "ze"), [o, f][1].public_send("flo" + "or") }
end
objs.each do |o|
  p [o, 2.5][0].public_send("no" + "ne")
rescue NoMethodError => e
  puts e.message
end
