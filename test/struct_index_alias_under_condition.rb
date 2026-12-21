Row = Struct.new(:x)
begin
  Row.saved(1)
rescue NoMethodError => e
  p e.message
end
p Row.respond_to?(:saved)
class << Row
  alias saved [] if ARGV.empty?
end
p Row.saved(4).x
p Row.respond_to?(:saved)

Pair = Struct.new(:a, :b)
class << Pair
  if ARGV.empty?
    alias build []
  end
  alias never [] unless ARGV.empty?
end
p Pair.build(1, 2).to_a
begin
  Pair.never(1, 2)
rescue NoMethodError => e
  p e.message
end

D = Data.define(:v)
class << D
  alias make [] if ARGV.empty?
end
p D.make(7).v

def via_def = Row.saved(9).x
p via_def
p [1, 2].map { |i| Row.saved(i).x }
p Pair.respond_to?(:never)
p Pair.public_send(:build, 5, 6).b
begin
  Pair.public_send(:never, 1, 2)
rescue NoMethodError => e
  p e.message
end

# A name the class answers anyway answers where the alias is not made.
Named = Struct.new(:a)
class << Named
  alias name [] if ARGV.size > 5
end
p Named.respond_to?(:name)
p Named.name
