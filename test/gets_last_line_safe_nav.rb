# io&.gets and io&.readline on a nil answer nil and leave $_ as it is
require 'stringio'
def g(io)
  $_ = "kept"
  r = io&.gets
  [r, $_]
end
def r(io)
  $_ = "kept"
  l = io&.readline
  [l, $_]
end
p g(StringIO.new("a\n")), g(nil), g(StringIO.new(""))
p r(StringIO.new("a\n")), r(nil)
