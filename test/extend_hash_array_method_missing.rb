# method_missing and respond_to_missing? on an extended Hash or Array, held in an instance variable, a constant,
# a local or a parameter, and through a collection.
module Ghost
  def method_missing(name, *args, &blk)
    return blk.call(name) if blk
    args.empty? ? name : [name, *args]
  end
  def respond_to_missing?(name, all) = name.to_s.start_with?("g") || super
end
class Box
  attr_reader :items
  def initialize
    @items = [3, 1, 2]
    @items.extend Ghost
  end
  def get = @items
  def probe = [@items.gfoo, @items.respond_to?(:gfoo), @items.respond_to?(:other), @items.respond_to?(:size), @items.respond_to?(:push, true)]
end
b = Box.new
p b.probe
p b.items.zork(1, 2), b.get.sort, b.get.zap { |n| n.to_s }
c = b.get
c << 9
p c.nope, c
TABLE = { "k" => 1 }
TABLE.extend(Ghost)
def pick(flag) = flag ? TABLE : { "k" => 2 }
r = pick(true)
p r.hello
begin
  pick(false).hello
rescue NoMethodError => e
  puts e.message
end
begin
  [1].freeze.extend(Ghost)
rescue => e
  p e.class, e.message
end
begin
  f = { a: 1 }.freeze
  f.extend(Ghost)
rescue => e
  p e.class, e.message
end
x = {}
p x.extend(Ghost).equal?(x)
p x.puts(1), x.any, x.empty?
def look(o)
  if o.is_a?(String) then o.upcase
  elsif o.respond_to?(:to_str) then o.to_str
  else o.gg
  end
end
p look("s"), look(x)
GC.start
200.times { y = { 1 => 2 }; y.extend(Ghost); y.a_name }
GC.start
z = 0
2000.times { w = { 1 => 2 }; z += 1 if w.respond_to?(:gfoo) }
p z, x.still
