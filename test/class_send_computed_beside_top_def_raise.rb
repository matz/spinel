# `self.class.send(name)` with a computed name in a program that requires
# bigdecimal: BigDecimal() is a top-level def every object answers, and its
# bare `raise` was read as reading self (Thread#raise answers the name), so
# the class's send was refused. On a Class value `raise` is Kernel's.
require "bigdecimal"

class Rec
  def self.states
    { "open" => 1 }
  end

  def enum_name(attr)
    (attr.to_s + "s").to_sym
  end

  def raw(state, attr)
    self.class.send(enum_name(attr))[state]
  end
end

p Rec.new.raw("open", "state")
p BigDecimal("1.5").to_s
