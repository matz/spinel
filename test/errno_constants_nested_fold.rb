# A relative Errno inside a scope that defines its own Errno names that one,
# so its constants keep their values. Only the top-level Errno folds a name
# to another class (EWOULDBLOCK to EAGAIN, a name the platform lacks to
# NOERROR).
class App
  module Errno
    ECHRNG = 123
    EWOULDBLOCK = 7
  end
  p Errno::ECHRNG
  p Errno::EWOULDBLOCK

  def self.read_in_method
    Errno::EWOULDBLOCK
  end
  p read_in_method

  class << self
    def read_in_singleton
      Errno::ECHRNG
    end
  end
  p read_in_singleton

  [1].each { p Errno::EWOULDBLOCK }

  # rooted, the top-level Errno still folds
  p ::Errno::EWOULDBLOCK
  p ::Errno::EWOULDBLOCK == ::Errno::EAGAIN
end

class App
  module Inner
    p Errno::EWOULDBLOCK
  end
end

class Sub < App
  p Errno::ECHRNG
end

# a scope with no Errno of its own reads the top-level one, also where its
# name or its superclass's name is the last segment of an owner's path
module B
  class App
    p Errno::EWOULDBLOCK
    p Errno::EWOULDBLOCK == Errno::EAGAIN
  end
  class Sub3 < App
    p Errno::EWOULDBLOCK
  end
end

module Outer
  module Mid
  end
end
Outer::Mid::Errno = 41
module Outer
  module Mid
    p Errno
  end
end
module Mid
  p Errno::EWOULDBLOCK
  p Errno::EWOULDBLOCK == Errno::EAGAIN
end

# 40 scopes with an Errno of their own
module M1; Errno = 1; end
module M2; Errno = 2; end
module M3; Errno = 3; end
module M4; Errno = 4; end
module M5; Errno = 5; end
module M6; Errno = 6; end
module M7; Errno = 7; end
module M8; Errno = 8; end
module M9; Errno = 9; end
module M10; Errno = 10; end
module M11; Errno = 11; end
module M12; Errno = 12; end
module M13; Errno = 13; end
module M14; Errno = 14; end
module M15; Errno = 15; end
module M16; Errno = 16; end
module M17; Errno = 17; end
module M18; Errno = 18; end
module M19; Errno = 19; end
module M20; Errno = 20; end
module M21; Errno = 21; end
module M22; Errno = 22; end
module M23; Errno = 23; end
module M24; Errno = 24; end
module M25; Errno = 25; end
module M26; Errno = 26; end
module M27; Errno = 27; end
module M28; Errno = 28; end
module M29; Errno = 29; end
module M30; Errno = 30; end
module M31; Errno = 31; end
module M32; Errno = 32; end
module M33; Errno = 33; end
module M34; Errno = 34; end
module M35; Errno = 35; end
module M36; Errno = 36; end
module M37; Errno = 37; end
module M38; Errno = 38; end
module M39; Errno = 39; end
module M40; Errno = 40; end

# a scope with no Errno of its own reads the top-level one
class Other
  p Errno::EWOULDBLOCK
  p Errno::EWOULDBLOCK == Errno::EAGAIN
end

module App::Leaf
  p Errno::EWOULDBLOCK
end

# (top-level ECHRNG is Errno::NOERROR on macOS, a class of its own on Linux)
p Errno::ECHRNG < SystemCallError
p Errno::EWOULDBLOCK
p ::Errno::EWOULDBLOCK
p Errno::EWOULDBLOCK == Errno::EAGAIN
begin
  raise Errno::EWOULDBLOCK
rescue Errno::EAGAIN => e
  p e.class
end
