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
