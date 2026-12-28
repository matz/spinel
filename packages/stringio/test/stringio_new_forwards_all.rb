# `new(...)` in a class method of a StringIO subclass hands on every argument
require "stringio"
class A < StringIO
  def self.fwd(...) = new(...)
end
class B < A; end
p A.fwd.string, B.fwd.class
p A.fwd(+"x").string, B.fwd(+"y", "r").closed_write?
