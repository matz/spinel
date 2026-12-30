# a constant more than one class holds, read by a name and on a class known only at run time
module Mixed
  MIXED = 1
end
module Apart
  TWICE = 9
end
class Base
  BASE = 2
  SHADOWED = 3
  TWICE = 7
end
class Own < Base
  include Mixed
  class Inner; end
  LIMIT = 4
  SHADOWED = 5
end
class Low < Own
  SHADOWED = 6
end
class Lone
  TWICE = 8
  ROOTED = 10
end
class Uses
  include Apart
end
ROOTED = 11

def read(k, n) = k.const_get(n)
def held(k, n) = k.const_defined?(n)

[:SHADOWED, :TWICE, :ROOTED, :BASE, :MIXED, :LIMIT, :NEVER].each do |n|
  [Low, Own, Base, Lone, Uses, Apart, Mixed, Object].each do |k|
    p [n, k, held(k, n), (read(k, n) rescue $!.message)]
  end
end
