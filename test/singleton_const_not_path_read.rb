# A constant that `class << self` writes lives in the singleton class, so a
# read of it through the class's name, bare or as a path, is a NameError.
# Another class's constant of the same name does not change that.
class Holder
  class << self
    SINGLE = :holder_single
  end

  class Child
    class << self
      DEEP = :child_deep
    end
  end
end

class Other
  SINGLE = :other_single
end

def show
  yield
rescue NameError => e
  puts "NameError: #{e.message}"
end

show { p Holder::SINGLE }
show { p Holder::Child::DEEP }
show { p Holder::Child::SINGLE }
p Other::SINGLE

class Holder
  def self.path_read = Holder::SINGLE
end
show { p Holder.path_read }
