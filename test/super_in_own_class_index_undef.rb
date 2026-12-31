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
