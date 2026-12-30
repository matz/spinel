# A send whose name a block takes out of an Array, a Hash or a String's words, in a program whose own classes have an
# `each` and a `map` too (every Struct has): the list's `each` is still Array's, and the send reaches every method.
Box = Struct.new(:size, :wide)
class Bag
  include Enumerable
  def initialize(*items) = @items = items
  def each(&) = (@items.each(&); self)
  def split(*) = [:size]
  def first(*) = :size
end
class App
  def start = puts("started")
  def stop = puts("stopped")
end
app = App.new
box = Box.new(3, 4)
app.send(ARGV[0])
ARGV.each { |cmd| app.send(cmd) }
"start stop".split.each { |w| app.send(w) }
%w[size wide].map { |k| "#{k}=" }.each { |m| box.send(m, 1) }
p box
{ "size" => 5 }.transform_keys { |k| "#{k}=" }.each { |m, v| box.send(m, v) }
p box
one, two = ARGV
app.send(two)
app.send(ARGV.first)
Bag.new(:start, :stop).each { |m| app.send(m) }
p Bag.new(1, 2).map { |x| x + 1 }, box.map { |x| x + 1 }
