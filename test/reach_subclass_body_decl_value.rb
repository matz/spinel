# A self-returning class-body declaration whose value is captured must still
# open the class's class side so calls on the captured Class value work.
class Base
  def initialize(v)
    @v = v
  end
end

class EscapedSub < Base
  def self.ping
    "escaped_ping"
  end

  $leaked = public_class_method(:ping)
end

puts $leaked.ping
