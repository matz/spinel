# A method made of a block, whose list has required parameters behind an optional one or a rest
class Box; end

o = Box.new
o.define_singleton_method(:last) { |x = 1, z| [x, z] }
p o.last(7), o.last(7, "s")
p o.last(*[7]), o.last(*[7, "s"]), o.last("s", *[2.5])
p [o, 1][0].last(:y), [o, 1][0].last(*[nil, :y]), o.send(:last, 3)

o.define_singleton_method(:mid) { |a, x = 1, y = 5, z| [a, x, y, z] }
p o.mid(7, 8), o.mid(7, 8, 9), o.mid(*[7, 8, 9, "s"])

o.define_singleton_method("both") do |x = "d", *r, y, z|
  next :nil if z.nil?
  [x, r, y, z]
end
p o.both(1, 2), o.both(1, 2, 3), o.both(*[1, 2, 3, 4, 5]), o.both(1, nil)

def pass(o, *w) = o.last(*w)
p pass(o, 7), pass(o, 7, 2.5)

begin
  o.last(*[])
rescue ArgumentError => e
  puts e.message
end
begin
  o.both(*[1])
rescue ArgumentError => e
  puts e.message
end

class Box
  %i[one two].each { |n| define_method(n) { |x = 1, z| [n, x, z] } }
  define_method(:rest) { |a, *r, z| [a, r, z] } if ARGV.empty?
end
p o.one(7), o.two(7, 8), o.two(*[9]), o.rest(1, 2), o.rest(*[1, 2, 3])
