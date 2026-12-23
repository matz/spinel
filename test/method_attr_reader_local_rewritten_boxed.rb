# o.method(:x) for an attr_accessor reader, where o is written again with
# a value the inference boxes.
class C
  attr_accessor :x, :y
end
o = C.new
o = [o].map { |v| v }[0]
p o.method(:x).call
o.y = 4
p o.method(:y).call
m = o.method(:x=)
m.call(7)
p o.x

# another class's value in the same local is CRuby's NameError, naming the method
o = [C.new, 3].map { |v| v }[ARGV.size + 1]
begin
  o.method(:x)
rescue NameError => e
  p e.class, e.message
end
