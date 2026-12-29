# readline on a value that may be a StringIO subclass with a gets of its own and the builtin readline, in a method that reads $_
require 'stringio'
class Up < StringIO
  def gets(*) = super&.upcase
end
def last(io)
  io.readline
  $_
end
p last([StringIO.new("a\n"), Up.new("b\n"), 3].first)
