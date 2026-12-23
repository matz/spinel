class CmxApp
  module Errno; end
end
module CmxM17; Errno = 17; end
module CmxApp::Leaf
  include CmxM17 if ARGV.size > 99
  p Errno::EWOULDBLOCK
  p Errno
end
module CmxRan
  include CmxM17 if ARGV.size < 99
  p Errno
  begin
    p Errno::ENOENT
  rescue TypeError => e
    p e.message
  end
end
