# an include under a condition in `class << self` mixes the module into the singleton class when it runs
module CondM; def hi = "M"; end
module CondN; def hi = "N"; def ho = "N.ho"; end
module CondUnused; def nope = :nope; end

class K
  class << self
    include CondM if ARGV.size < 100
  end
end
p K.hi

class J
  class << self
    def ho = "J.ho"
    include CondN
    unless ARGV.size > 100 then include CondM end
    def own = :own
  end
end
p J.hi, J.ho, J.own

module Z
  class << self
    include CondM if ARGV.empty?
  end
end
p Z.hi

class L
  class << self
    if ARGV.size > 100
      include CondUnused
    else
      include CondN
    end
  end
end
p L.ho
begin
  L.nope
rescue NoMethodError => e
  puts e.message
end

# a predicate that looks at the singleton class's methods sees it as it
# stands at the include, before a later def
class Late
  class << self
    include CondM if Late.respond_to?(:late)
    def late = 1
  end
end
p Late.respond_to?(:hi)

# a constant the singleton class body sets is the one the predicate reads
class ConstK
  FLAG = true
  class << self
    FLAG = false
    include CondM if FLAG
  end
end
p ConstK.respond_to?(:hi)

# a class with its own singleton `extend` does not have it called
class OwnExt
  def self.extend(*) = puts("own extend")
  class << self
    include CondM if ARGV.empty?
  end
end
p OwnExt.hi

# the class body's value stays its last statement's
v = class ValK
  class << self
    include CondM if ARGV.empty?
    def own = :own
  end
  :tail
end
p v, ValK.hi
