# A singleton alias of a Struct class's [] called on a local that holds the
# class and may hold another value answers as on the constant.
Row = Struct.new(:x)
class << Row
  alias saved []
end
class Other
  def self.saved(n) = n * 10
end
k = Row
p k.saved(4).x
p k.send(:saved, 5).x
k = 5 if ARGV.size > 99
j = Row
j = Other if ARGV.empty?
p j.saved(3)
j = Row if ARGV.size > 99
m = Row
m = "s" if ARGV.empty?
begin
  m.saved(1)
rescue NoMethodError => e
  puts e.message
end
