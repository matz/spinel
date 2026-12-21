# The same class can read Object's constant only from its nested reopening.
V = 10
class Bare < BasicObject
  def self.outside = V
end
class Object
  class ::Bare
    V = 20 unless ::ARGV.empty?
    def self.inside = V
  end
end
p Bare.inside
begin
  p Bare.outside
rescue NameError => e
  p e.class
end
