# A module included into StringIO has a print of its own: a bare print on a
# StringIO is given no last line to write.
require "stringio"

module Quiet
  def print(*a) = :quiet
end

class StringIO
  include Quiet
end

$stdin = StringIO.new("line\n")
gets
s = StringIO.new
s.print
p s.string
