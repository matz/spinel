# a class body in a block that runs once (1.times, tap, a one-element each):
# an extend or include there takes effect where it runs, not from the start

class Base
  def self.t = "base"
  def u = "base"
end
module Loud
  def t = "loud"
  def u = "loud"
end

1.times do
  class G < Base
    p t
    extend Loud
    p t
  end
end

tap do
  class H < Base
    p new.u
    include Loud
    p new.u
  end
end

[1].each do
  class J < Base
    p t
    extend Loud
    p t
  end
end
