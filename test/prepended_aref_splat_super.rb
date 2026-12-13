module ArrayAref
  def [](*args) = [:array, super(*args)]
end
module HashAref
  def [](*args) = [:hash, super(*args)]
end
module MatchAref
  def [](*args) = [:match, super(*args)]
end
class Array; prepend ArrayAref; end
class Hash; prepend HashAref; end
class MatchData; prepend MatchAref; end

p [10, 20][0]
p [10, 20, 30][1, 2]
p [10, 20, 30][0..1]
p [10, 20][-1]
p({1 => 2}[1])
p({1 => 2}[5])
m = "abc".match(/(b)(c)/)
p m[0]
p m[1, 2]
p m[2]
begin
  [1, 2][0, 1, 2]
rescue ArgumentError => e
  puts e.message
end
begin
  m[0, 1, 2]
rescue ArgumentError => e
  puts e.message
end
