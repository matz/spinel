# a literal block, which the builtin gets and readline do not call, and a receiver typed as a StringIO beside a subclass with its own gets
require 'stringio'
class Up < StringIO
  def gets(*) = "up"
end
def b(io)
  $_ = "kept"
  r = io&.gets { raise "not called" }
  [r, $_]
end
def l(io)
  $_ = "kept"
  r = io&.readline
  [r, $_]
end
def lb(io)
  $_ = "kept"
  n = 3
  r = io&.readline { |x| n += x }
  [r, $_, n]
end
def o(io)
  $_ = "kept"
  [io&.gets, $_]
end
p b(StringIO.new("a\n")), b(nil)
p l(StringIO.new("a\n")), l(nil)
p lb(StringIO.new("a\n")), lb(nil)
p o(Up.new("z\n")), o(nil), o(StringIO.new("z\n"))
