# A class macro called by an alias, after another macro in the same class body,
# where no macro of the program names a method it computes.
class Base
  def self.limit(value)
    const_set(:MAX, value)
  end

  def self.floor(value)
    const_set(:MIN, value)
  end

  class << self
    alias_method :lim, :limit
    alias low floor
  end
end

class First < Base
  lim 1
  floor 2
end

class After < Base
  floor 3
  lim 4
end

class Twice < Base
  low 5
  lim 6
end

p First::MAX, First::MIN
p After::MAX, After::MIN
p Twice::MAX, Twice::MIN
