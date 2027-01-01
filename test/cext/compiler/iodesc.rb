require_relative "iodesc"
require "socket"
class Wrapped
  def initialize(io) = @io = io
  def to_io = @io
end
class Numbered
  def fileno = 42
end
def tried
  p yield
rescue TypeError, IOError => e
  p e.message
end

r, w = IO.pipe
p IOAccess.descriptor(r) == r.fileno
p IOAccess.descriptor(w) == w.fileno
p IOAccess.descriptor($stdout)
p IOAccess.descriptor(Numbered.new)
p IOAccess.check(r).equal?(r)
p IOAccess.check(Wrapped.new(w)).equal?(w)
p IOAccess.required(Wrapped.new(r)).equal?(r)
p IOAccess.check(42)
p IOAccess.check(Wrapped.new(nil))
tried { IOAccess.required(Wrapped.new(nil)) }
tried { IOAccess.check(Wrapped.new(1)) }
tried { IOAccess.required(5) }
tried { IOAccess.descriptor(nil) }
tried { IOAccess.descriptor(Wrapped.new(w)) }
w.close
tried { IOAccess.descriptor(w) }
r.close
tried { IOAccess.required(nil) }
tried { IOAccess.required(false) }
class PrivateIO
  private
  def to_io = $stdout
  def fileno = 43
end
tried { IOAccess.check(PrivateIO.new).equal?($stdout) }
tried { IOAccess.descriptor(PrivateIO.new) }
File.open(File::NULL, "r") do |f|
  p IOAccess.descriptor(f) == f.fileno
end
left, right = UNIXSocket.pair
p IOAccess.descriptor(left) == left.fileno
p IOAccess.required(Wrapped.new(right)).equal?(right)
left.close
right.close
