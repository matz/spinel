class First; end
class Other
  def self.origin = :own
end
class Object
  def origin = :inherited
end

a = [First, String][ARGV.size]
b = [Other, String][ARGV.size]
before = a.method(:origin)
own = b.method(:origin)
class First
  def self.origin = :new
end
p before.call, own.call, a.method(:origin).call
