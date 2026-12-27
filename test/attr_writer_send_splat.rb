# public_send of an attribute's writer with a splat on a receiver of one
# known class: the writer takes the splat's one element, not the whole
# Array, and another count is the ArgumentError. The same for a run-time
# name, a Struct member, a subclass, and a singleton writer.
class Row
  attr_accessor :size, :name
  class << self
    attr_accessor :size
  end
end
class Sub < Row; end

r = Row.new
r.size = 1
args = [9]
r.public_send(:size=, *args)
p r.size
p r.public_send(:size=, *[7])
p r.size
n = :size=
r.public_send(n, *[3])
p r.size
r.send(:name=, *["x"])
p r.name
begin
  r.public_send(:size=, *[1, 2])
rescue ArgumentError => e
  p e.message
end
begin
  r.public_send(:size=, *[])
rescue ArgumentError => e
  p e.message
end
p r.size

s = Sub.new
s.size = 1
s.public_send(:size=, *[5])
p s.size

Row.size = 1
Row.public_send(:size=, *[9])
p Row.size

pair = Struct.new(:size).new(1)
pair.public_send(:size=, *[9])
p pair.size

r.freeze
begin
  r.public_send(:size=, *[9])
rescue FrozenError
  p :frozen
end
p r.size
