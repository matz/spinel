# `defined?(m::Type)` with m a value, where classes in several scopes are
# named Type: "constant" where the class or module m is has it, nil where
# the lookup would raise.
module M
  class A
    class Type; end
    def self.asked = defined?(self::Type)
  end
  class B
    class Type; end
  end
  class None
    def self.asked = defined?(self::Type)
  end
end
class Type; end
class Kid < M::A; end
module W
  module In
    class Type; end
  end
end

[M::A, Kid, M::None, Object, 5, nil].each { |m| p defined?(m::Type) }
p M::A.asked, M::None.asked
m = M::A
p defined?(m::Type::Nope), defined?(m::Type.new), defined?(m::Type.zork)
m = W
p defined?(m::In::Type)

def tr(x)
  puts "read"
  x
end
p defined?(tr(M::A)::Type), defined?(tr(M::None)::Type), defined?(tr(5)::Type)
p defined?(raise("no")::Type), defined?(nothing_here::Type)
puts "has" if defined?(tr(M::B)::Type)
puts "has not" unless defined?(tr(M::None)::Type)

# a class made where the program may not go
module M
  class Later; end
end
unless ARGV.empty?
  class M::Later
    class Type; end
  end
end
m = M::Later
p defined?(m::Type)
begin
  m::Type
rescue NameError => e
  puts e.message
end
