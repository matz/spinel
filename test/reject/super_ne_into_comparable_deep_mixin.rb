# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Comparable is not supported
# However many modules it comes through (CRuby prints :hit).
module M0
  def !=(o) = :hit
end
module M1
  include M0
end
module M2
  include M1
end
module M3
  include M2
end
module M4
  include M3
end
module M5
  include M4
end
module M6
  include M5
end
module M7
  include M6
end
module M8
  include M7
end
module M9
  include M8
end
module M10
  include M9
end
module M11
  include M10
end
module M12
  include M11
end
module Comparable
  include M12
end
class K < Time
  def !=(o) = super
end
p(K.at(0) != 1)
