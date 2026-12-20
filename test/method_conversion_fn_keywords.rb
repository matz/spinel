# A Method of a conversion function hands keywords on: exception: false
# answers nil for text it cannot convert.
m = method(:Integer)
p m.call("z", exception: false)
p m.call("12")
p m.call("ff", 16)
p m.call("zz", 16, exception: false)
f = method(:Float)
p f.call("x", exception: false)
p f.call("1.5")
p [method(:Integer)][0].call("7")
p %w[1 x 3].map { |s| m.call(s, exception: false) }
begin
  m.call("z")
rescue ArgumentError => e
  puts e.message
end
