# A writer that an alias makes, in a reopened StringIO or in a subclass,
# sees the values a write gets, as they are.
class Integer; def to_s(*) = "I"; end
require "stringio"
class StringIO
  def myputs(*a) = write(a.map(&:inspect).join("\n") + "\n")
  alias puts myputs
end
s = StringIO.new
s.puts 9
p s.string
class Own < StringIO
  alias_method :orig_write, :write
  def wr(*a) = orig_write(*a.map(&:inspect))
  alias_method :write, :wr
end
o = Own.new
o.print 1
p o.string
