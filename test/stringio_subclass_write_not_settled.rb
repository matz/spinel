# A StringIO subclass's write that does not stand from the start (in a
# method, in a later class body, in a mixin that is not included or that
# takes it away) leaves puts, print and << to StringIO's own write.
require "stringio"

class InMethod < StringIO
  def setup
    def write(s) = super(s.to_s.upcase)
  end
end
a = InMethod.new
a.puts "x"
p a.string

module M
  def write(s) = super(s.to_s.upcase)
end
class NotIncluded < StringIO
  include M if 1 > 2
end
b = NotIncluded.new
b.puts "a"
p b.string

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

# print with no argument hands $_ (here nil) to the write
class Ins < StringIO
  def write(s) = super(s.inspect)
end
w = Ins.new
w.print
w.print 1
p w.string
class Plain < StringIO
  def write(s) = super
end
w = Plain.new(+"")
w.close_write
begin
  w.print
  p :ok
rescue IOError => e
  p e.message
end

class Later < StringIO; end
l = Later.new
l.puts "x"
p l.string
class Later
  def write(s) = super(s.upcase)
end
