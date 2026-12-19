class Base
  include Enumerable
  def run
    reduce(1)
  rescue StandardError => e
    p e.class
  end
end
# A single lookup may span more modules than a single method has versions.
class K < Base
  module M0; include Enumerable; end; prepend M0
  module M1; include Enumerable; end; prepend M1
  module M2; include Enumerable; end; prepend M2
  module M3; include Enumerable; end; prepend M3
  module M4; include Enumerable; end; prepend M4
  module M5; include Enumerable; end; prepend M5
  module M6; include Enumerable; end; prepend M6
  module M7; include Enumerable; end; prepend M7
  module M8; include Enumerable; end; prepend M8
  module M9; include Enumerable; end; prepend M9
  module M10; include Enumerable; end; prepend M10
  module M11; include Enumerable; end; prepend M11
  module M12; include Enumerable; end; prepend M12
  module M13; include Enumerable; end; prepend M13
  module M14; include Enumerable; end; prepend M14
  module M15; include Enumerable; end; prepend M15
  module M16; include Enumerable; end; prepend M16
  module M17; include Enumerable; end; prepend M17
  module M18; include Enumerable; end; prepend M18
  module M19; include Enumerable; end; prepend M19
  module M20; include Enumerable; end; prepend M20
  module M21; include Enumerable; end; prepend M21
  module M22; include Enumerable; end; prepend M22
  module M23; include Enumerable; end; prepend M23
  module M24; include Enumerable; end; prepend M24
  module M25; include Enumerable; end; prepend M25
  module M26; include Enumerable; end; prepend M26
  module M27; include Enumerable; end; prepend M27
  module M28; include Enumerable; end; prepend M28
  module M29; include Enumerable; end; prepend M29
  module M30; include Enumerable; end; prepend M30
  module M31; include Enumerable; end; prepend M31
  module M32; include Enumerable; end; prepend M32
  module M33; include Enumerable; end; prepend M33
  module M34; include Enumerable; end; prepend M34
  module M35; include Enumerable; end; prepend M35
  module M36; include Enumerable; end; prepend M36
  module M37; include Enumerable; end; prepend M37
  module M38; include Enumerable; end; prepend M38
  module M39; include Enumerable; end; prepend M39
  module M40; include Enumerable; end; prepend M40
  module M41; include Enumerable; end; prepend M41
  module M42; include Enumerable; end; prepend M42
  module M43; include Enumerable; end; prepend M43
  module M44; include Enumerable; end; prepend M44
  module M45; include Enumerable; end; prepend M45
  module M46; include Enumerable; end; prepend M46
  module M47; include Enumerable; end; prepend M47
  module M48; include Enumerable; end; prepend M48
  module M49; include Enumerable; end; prepend M49
  module M50; include Enumerable; end; prepend M50
  module M51; include Enumerable; end; prepend M51
  module M52; include Enumerable; end; prepend M52
  module M53; include Enumerable; end; prepend M53
  module M54; include Enumerable; end; prepend M54
  module M55; include Enumerable; end; prepend M55
  module M56; include Enumerable; end; prepend M56
  module M57; include Enumerable; end; prepend M57
  module M58; include Enumerable; end; prepend M58
  module M59; include Enumerable; end; prepend M59
  module M60; include Enumerable; end; prepend M60
  module M61; include Enumerable; end; prepend M61
  module M62; include Enumerable; end; prepend M62
  module M63; include Enumerable; end; prepend M63
  module M64; include Enumerable; end; prepend M64
end
def explicit(x)
  x.reduce(1)
rescue StandardError => e
  p e.class
end

k = K.new
k.run
explicit(k)
class K
  undef_method :reduce
end
k.run
explicit(k)
