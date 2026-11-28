# pp of an object whose own inspect is built from to_s ("#<Conn:0x... redacted>")
# prints that inspect, as CRuby does; the default form (">" alone or " @ivar="
# after the address) is still laid out by instance variables. pp took the
# prefix for the default inspect and printed the instance variables.
require "pp"
class Conn
  def initialize(secret)
    @secret = secret
  end
  def inspect
    "#{to_s.chomp(">")} redacted>"
  end
end
c = Conn.new("example-secret")
puts c.pretty_inspect.sub(/0x[0-9a-f]+/, "0xX")
class Plain
  def initialize = @v = 1
end
puts Plain.new.pretty_inspect.sub(/0x[0-9a-f]+/, "0xX")
class Bare; end
puts Bare.new.pretty_inspect.sub(/0x[0-9a-f]+/, "0xX")
