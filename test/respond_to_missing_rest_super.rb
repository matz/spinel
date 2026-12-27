# super in a respond_to_missing? that takes a rest is false.
class Plain
  def respond_to_missing?(*) = super
end

class Named
  def respond_to_missing?(*args) = args[0] == :yo || super
end

class Lead
  def respond_to_missing?(name, *) = name == :hi || super
end

class Both
  def initialize(c) = (@c = c)
  def respond_to_missing?(n, p = false) = @c.respond_to?(n, p) || super
end

class Meta
  def self.respond_to_missing?(*) = super
end

p Plain.new.respond_to?(:q), Plain.new.respond_to?(:puts, true)
p Named.new.respond_to?(:yo), Named.new.respond_to?(:q)
p Lead.new.respond_to?(:hi), Lead.new.respond_to?(:q, true)
p Both.new([]).respond_to?(:push), Both.new([]).respond_to?(:zork)
p Meta.respond_to?(:zork), Meta.respond_to?(:name)
p [Plain.new, Named.new].map { |x| x.respond_to?(:yo) }
