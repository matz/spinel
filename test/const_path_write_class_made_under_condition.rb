# A constant written through the path of a class whose header is under a
# condition or in a loop is that class's, not the top-level one of the name,
# and its write raises NameError where no header ran.
if ARGV.empty? then class Leaf; end end
Leaf::SIZE = 6
SIZE = 0
p Leaf::SIZE
p Leaf.const_get(:SIZE)
p SIZE
n = 0
while n < 1 do
  n += 1
  class Leaf2; end
end
Leaf2::SIZE = 7
p Leaf2::SIZE
p SIZE
if ARGV.size > 5 then class Leaf3; end end
begin
  Leaf3::SIZE = 8
rescue NameError => e
  p e.message
end
p SIZE
