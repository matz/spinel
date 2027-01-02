class Base
  attr_reader :a

  def set(a = 1) = @a = a
  alias initialize set
end

class Below < Base
  def initialize(a) = super(a + 1)
end

class Bare < Base; end

class Other
  attr_reader :a

  def set(a) = @a = a
  alias_method :initialize, :set
end

p Base.new.a, Base.new(3).a
p Below.new(3).a, Bare.new(4).a
p Other.new("s").a

b = Base.new(5)
p b.set(6), b.a
p b.respond_to?(:initialize), b.respond_to?(:set)
begin
  b.initialize(7)
rescue NoMethodError
  puts "private"
end

class Above
  def set(a) = @a = a
end

class Under < Above
  alias initialize set
end

p Under.new(8).respond_to?(:initialize)
