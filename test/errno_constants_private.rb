# Errno.const_get with a literal name reads a private constant of a
# program's `module Errno`, and a listed name a multiple assignment writes
# there is its value, as is one a nested `module ::Errno` writes (EBADR and
# EL2HLT are Errno::NOERROR on macOS, classes on Linux).
module Errno
  ENOENT = 123
  EBADR, EXTRA2 = 126, 2
  private_constant :ENOENT
end
p Errno.const_get(:ENOENT)
p Errno::EBADR
p Errno::EXTRA2
begin
  Errno::ENOENT
rescue NameError => e
  p e.class
end
module Outer
  module ::Errno
    EL2HLT = 127
  end
end
p Errno::EL2HLT
# a write to a nested Errno leaves the top-level alias folded: one defined
# in the same body, one defined as App1::Errno, one defined in an earlier
# body of the module, and one a superclass defines
module App
  module Errno; end
  Errno::EWOULDBLOCK = 123
end
p Errno::EWOULDBLOCK == Errno::EAGAIN
module App1; end
module App1::Errno; end
module App1
  Errno::EWOULDBLOCK = 9
end
p Errno::EWOULDBLOCK == Errno::EAGAIN
module App2
  module Errno; end
end
module App2
  Errno::EWOULDBLOCK = 8
end
p Errno::EWOULDBLOCK == Errno::EAGAIN
class Base
  module Errno; end
end
class Sub < Base
  Errno::EWOULDBLOCK = 7
end
p Errno::EWOULDBLOCK == Errno::EAGAIN
