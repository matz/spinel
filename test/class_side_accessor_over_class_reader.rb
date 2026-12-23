# `class << self; attr_accessor :name` answers what was written, over Class and Module's own reader.
class C
  class << self
    attr_accessor :name
  end
end
p C.name
C.name = "x"
p C.name, C.to_s, C.inspect, C
class D
  class << self; attr_reader :name, :superclass, :to_s; end
  @name = "d"
end
p D.name, D.superclass
class E < C; end
p E.name
E.name = "e"
p E.name, C.name
k = [C, E][ARGV.size]
p k.name
class F
  class << self; attr_writer :name; end
end
F.name = 1
p F.name
module M
  class << self; attr_accessor :name; end
end
p M.name
M.name = :m
p M.name, M
class H
  class << self; attr_accessor :ancestors, :hash; end
end
p H.ancestors, H.hash
class Z; end
p [C, Z][ARGV.size + 1].name
def refused(x)
  x.name(123)
rescue ArgumentError => e
  e.message
end
p [refused(:sym), refused(C), refused(E)]

# an accessor beside a visibility word, an undef_method or `Class.new` of its class is left as written
class Fixed
  class << self; attr_accessor :name; end
  class << self; undef_method :name=; end
end
begin
  Fixed.name = "z"
rescue NoMethodError => e
  puts e.name
end

class Hidden
  class << self; attr_accessor :name; end
  class << self; private :name; end
end
class Below < Hidden; end
begin
  p Below.name
rescue NoMethodError => e
  puts e.name
end

class Copied
  class << self; attr_accessor :name; end
end
p Class.new(Copied).name
