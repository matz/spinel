# An include of Comparable or Enumerable in a class body's begin that runs for sure is there for the operators
class Version
  begin
    include Comparable
  rescue NameError => e
    puts e.message
  end
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end
p Version.new(1) < Version.new(2), Version.new(1) >= Version.new(2)
a = Version.new(3)
b = Version.new(3)
p a <= b, a > b, a == b

# a subclass, with its own <=>
class Reverse < Version
  def <=>(other) = -super
end
p Reverse.new(1) < Reverse.new(2), Reverse.new(1) > Reverse.new(2)

# Enumerable
class Run
  begin
    include Enumerable
  rescue NameError
    puts "no"
  end
  def initialize(n) = @n = n
  def each
    yield @n
    yield @n + 1
  end
end
p Run.new(1).sum, Run.new(1).each_slice(1).to_a, Run.ancestors.first(2)

# two in a row, and an alias behind them
class Span
  begin
    include Comparable
    include Enumerable
    def first_value = @n
    alias_method :low, :first_value
  rescue NameError
    puts "no"
  end
  def initialize(n) = @n = n
  def <=>(other) = low <=> other.low
  def each
    yield @n
    yield @n + 1
  end
end
p Span.new(1) < Span.new(2), Span.new(1).sum, Span.new(4).low
p Span.ancestors.first(3)
case Span.new(1)
when Comparable then puts "comparable"
end

# a reopening that brings it later
class Late
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end
begin
  p Late.new(1) < Late.new(2)
rescue NoMethodError => e
  puts e.message
end
class Late
  begin
    include Comparable
  ensure
    puts "late"
  end
end
p Late.new(1) < Late.new(2)
