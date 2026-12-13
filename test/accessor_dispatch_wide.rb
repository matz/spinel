# The accessor's last class used to fall off a 32-entry list. The
# receiver class and the owner of the inherited method can differ.
module Pick
  class << self
    attr_accessor :model
  end
end

class Base
  def self.read(x) = x
  def self.who = name
end
class M1 < Base; end
class M2 < Base; end
class M3 < Base; end
class M4 < Base; end
class M5 < Base; end
class M6 < Base; end
class M7 < Base; end
class M8 < Base; end
class M9 < Base; end
class M10 < Base; end
class M11 < Base; end
class M12 < Base; end
class M13 < Base; end
class M14 < Base; end
class M15 < Base; end
class M16 < Base; end
class M17 < Base; end
class M18 < Base; end
class M19 < Base; end
class M20 < Base; end
class M21 < Base; end
class M22 < Base; end
class M23 < Base; end
class M24 < Base; end
class M25 < Base; end
class M26 < Base; end
class M27 < Base; end
class M28 < Base; end
class M29 < Base; end
class M30 < Base; end
class M31 < Base; end
class M32 < Base; end
class Last < Base
  def self.read(x) = [x, :last]
end

def read(x)
  p Pick.model.read(x)
  p Pick.model.who
end

Pick.model = M1
read(1)
Pick.model = M2
Pick.model = M3
Pick.model = M4
Pick.model = M5
Pick.model = M6
Pick.model = M7
Pick.model = M8
Pick.model = M9
Pick.model = M10
Pick.model = M11
Pick.model = M12
Pick.model = M13
Pick.model = M14
Pick.model = M15
Pick.model = M16
Pick.model = M17
Pick.model = M18
Pick.model = M19
Pick.model = M20
Pick.model = M21
Pick.model = M22
Pick.model = M23
Pick.model = M24
Pick.model = M25
Pick.model = M26
Pick.model = M27
Pick.model = M28
Pick.model = M29
Pick.model = M30
Pick.model = M31
Pick.model = M32
read(32)
Pick.model = Last
read(33)
Pick.model = M1
read(34)
