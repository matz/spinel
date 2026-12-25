# A call on a boxed receiver whose only method of the name is in a module
# nothing includes answers no object: beside a parameter that takes an
# Integer, it builds and raises NoMethodError.
class Result
  def initialize(guard = -1, defaults = -1)
    @defaults = defaults
  end

  def total = @defaults
end

class Signed
  #: (?Integer guard, ?Integer defaults) -> void
  def initialize(guard = -1, defaults = -1)
    @defaults = defaults
  end

  def total = @defaults
end

class Router
  def self.match(route) = Result.new(1, route.defaults)
  def self.signed(route) = Signed.new(1, route.defaults)
end

module Names
  #: () -> String
  def defaults = "none"
end

[1, "x"].each do |route|
  Router.match(route)
rescue NoMethodError => e
  puts e.message
end
[2, "y"].each do |route|
  Router.signed(route)
rescue NoMethodError => e
  puts e.message
end
p Result.new(1, 2).total, Signed.new(1, 3).total
