# A push or an element store through `m::L`, with m a class or module
# known only at run time, stores into whichever class's L m holds: each
# typed Array the path can read becomes the general Array when the value
# is of a kind it cannot hold, as a push through any other path does.
module Reg
  LIST = [+"a"]
  IDX = [+"i"]
end
module Other
  LIST = [1.5]
  IDX = [2]
end
k = "Other"
Object.const_get(k)::LIST << "s"
p Other::LIST, Reg::LIST

def add(m, v) = m::LIST << v
add(Reg, 3)
p Reg::LIST

[Reg, Other].each { |m| m::IDX[2] = nil }
p Reg::IDX, Other::IDX

class Base
  ROWS = [1]
end
class Kid < Base
end
class Lone
  ROWS = [:x]
end
kl = [Kid, Lone][0]
kl::ROWS << "r"
kl = [Kid, Lone][1]
kl::ROWS.push(4)
p Base::ROWS, Lone::ROWS

module Same1
  L = [+"p"]
end
module Same2
  L = [+"q"]
end
m = [Same1, Same2][1]
m::L << 1
m::L.concat([:c])
p Same1::L, Same2::L
