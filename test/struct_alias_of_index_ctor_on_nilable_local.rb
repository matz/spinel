# A Struct or Data class's singleton alias of its constructor `[]`, called
# on a local that holds the class or nil: the class's constructor, and
# nil's NoMethodError where the local holds nil.
Row = Struct.new(:value)
class << Row
  alias make []
end
k = Row
k = nil if ARGV.size > 99
p k.make(4), Row.make(5)

D = Data.define(:v)
class << D
  alias make []
  def [](v) = :over
end
d = D
d = nil if ARGV.size > 99
p d.make(1), D[3]

m = Row
m = nil if ARGV.empty?
begin
  m.make(1)
rescue NoMethodError => e
  puts e.message
end
