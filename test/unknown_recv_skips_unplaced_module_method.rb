# A call on a receiver no class answers is not typed by the method of the
# name in a module nothing includes: the argument a constructor whose
# signature takes an Integer is given is the call's NoMethodError.
require "uri"

class Result
  #: (?Integer guard, ?Integer defaults) -> void
  def initialize(guard = -1, defaults = -1)
    @defaults = defaults
  end

  def total = @defaults
end

class Router
  def self.match(route)
    Result.new(route.guard, route.defaults)
  end
end

module Names
  #: () -> String
  def defaults
    "none"
  end
end

module Used
  def tag = "used"
end

class Placed
  include Used
end

p Router.match(1) if ARGV.size > 5
p Placed.new.tag
p Result.new(1, 2).total
p :done
