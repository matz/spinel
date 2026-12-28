# A StringIO's subclass with an attribute named gets: its answer leaves $_ alone.
require 'stringio'
class Sub < StringIO
  attr_reader :gets
  def initialize(s) = (super(s); @gets = "sub")
end
def typed
  $_ = "before"
  v = Sub.new("a\n").gets
  p [v, $_]
end
def mixed(io)
  $_ = "before"
  v = io.gets
  p [v, $_]
end
typed
mixed(Sub.new("b\n"))
mixed(StringIO.new("c\n"))
