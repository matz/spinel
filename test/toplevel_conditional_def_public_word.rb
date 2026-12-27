# A top-level def under a condition that `public :name` makes public, called on
# an object while another class defines a method of the name.
unless ARGV.any? then def flags = "top" end
public :flags
class Base; end
class Pair < Base; def flags = [3]; end
class Other; def flags = :other; end
def go(x)
  p x.flags
end
go(Base.new)
go(Pair.new)
go(Other.new)
go(4)
go(nil)
p Base.new.flags, flags

if ARGV.any?
  def level(n) = n
else
  def level(n = 1) = n + 1
end
begin
  Base.new.level(2)
rescue NoMethodError => e
  puts e.message
end
public :level
module Counter
  def level(n) = n * 10
end
class Meter; include Counter; end
[Base.new, Meter.new].each { |x| p x.level(4) }
p Base.new.level

if ARGV.size > 90
  def missing = 1
end
class Holder; def missing = 2; end
[Holder.new, Base.new].each do |x|
  p x.missing
rescue NoMethodError => e
  puts e.message
end
