# A write that the program takes away (remove_method, also in a mixin,
# through send, or by a name in a constant) leaves puts, print and << to
# StringIO's own write.
require "stringio"
class Gone < StringIO
  def write(s) = super(s.to_s.upcase)
end
class Gone
  remove_method :write
end
g = Gone.new
g.puts "a"
g << "b"
p g.string

module Taken
  def write(s) = super(s.to_s.upcase)
  remove_method :write
end
class TakenAway < StringIO
  include Taken
end
b = TakenAway.new
b.print "a"
p b.string

N = :write
class ByConst < StringIO
  def write(s) = super(s.to_s.upcase)
  remove_method N
end
u = ByConst.new
u.puts "a"
p u.string

module M
  def self.included(base)
    base.send(:remove_method, :write)
  end
end
class BySend < StringIO
  def write(s) = super(s.to_s.upcase)
  include M
end
a = BySend.new
a.puts "x"
a << "y"
p a.string
# A write that reaches StringIO's write through super_method.
class BySuper < StringIO
  def write(s) = method(:write).super_method.call(s)
end
y = BySuper.new
y.puts "s"
p y.string
