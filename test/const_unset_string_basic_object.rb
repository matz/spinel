# The fallback for an unset class constant cannot reach Object here.
X = "outside"
class Tiny < BasicObject
  def self.read
    p X
    nil
  end
  X = "inside" unless ::ARGV.empty?
end
begin
  Tiny.read
rescue NameError => e
  p e.class
end
