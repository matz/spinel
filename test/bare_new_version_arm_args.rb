# A bare `new` in a version entry's arm reaches the class's own `new` of
# that version, here Day.civil through `alias_method :new, :civil`, so its
# arguments type civil's parameters. Stamp's `new` is defined between two
# calls of `make`, which builds a Stamp with a String: the build refused
# the entry ("a method argument given a String, which no conversion keeps
# in its sp_int slot"), as civil's year stayed an Integer.
class Day
  def initialize(year)
    @year = year
  end
  attr_reader :year

  class << self
    def civil(year = -4712, month = 1)
      o = allocate
      o.send(:initialize, year + month - 1)
      o
    end
    alias_method :new, :civil
  end
end

class Stamp < Day
end

class Join
  def initialize(left, right = nil)
    @left = left
  end
  attr_reader :left
end

def make(klass, a, b)
  klass.new(a, b)
end

p Stamp.new(2001, 2).year
p make(Join, "sql", nil).left

class Stamp
  class << self
    def new(*args)
      o = allocate
      o.send(:initialize, args.first)
      o
    end
  end
end

p make(Stamp, "sql", nil).year
p make(Join, "on", 1).left
