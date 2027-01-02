# spinel: share
# A compare raises for a class that has undefined an `==` that takes a block,
# which the boxed compare cannot call, as for any other.

class Held
  def ==(o, &b)
    [1].each { b&.call(o) }
    true
  end
end
p Held.new.equal?(3)
class Held
  undef ==
end
begin
  p [Held.new].include?(Held.new)
rescue NoMethodError => e
  puts e.message
end
