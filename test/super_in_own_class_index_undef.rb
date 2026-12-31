# An ancestor that undefines `[]` on its class side leaves a super in a
# subclass's own `self.[]` nothing to reach.
class Base < Array
  class << self
    undef_method :[]
  end
end
class Sub < Base
  def self.[](*args) = super
end
begin
  p Sub[1]
rescue NoMethodError => e
  puts e.message
end

# An undef on another class's side, on the class's own or below it is not in
# the way.
module Tools
  class Deep < Array
    class << self
      undef_method :[]
    end
  end
end
class Plain < Array
  def self.[](*args) = super
end
class Low < Plain
  class << self
    undef_method :[]
  end
end
class Own < Array
  class << self
    undef_method :[]
  end
  def self.[](*args) = super
end
p Plain[1], Own[2]
