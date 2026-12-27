# A class whose own constant has not been written yet reads the one it
# inherits, however the constant is asked for.
class Base; end
class Kid < Base; end
module Mixed; end
class User; include Mixed; end

if ARGV.size == 0
  Base::SIZE = 1
  Mixed::NAME = "mixed"
else
  Kid::SIZE = 2
  User::NAME = "own"
end

p Kid::SIZE, Base::SIZE
p Kid.const_get(:SIZE), Kid.const_defined?(:SIZE), Kid.const_defined?(:SIZE, false)
p defined?(Kid::SIZE), Kid.constants, Kid.constants(false)
p User::NAME, User.const_get(:NAME), defined?(User::NAME)
[Kid, Base].each { |k| p k::SIZE, defined?(k::SIZE) }
begin
  Kid.const_get(:SIZE, false)
rescue NameError => e
  puts e.message
end

# neither has run
class Top; end
class Low < Top; end
if ARGV.size > 0
  Top::GONE = 1
  Low::GONE = 2
end
begin
  Low::GONE
rescue NameError => e
  puts e.message
end
p defined?(Low::GONE), Low.constants
k = [Low, Top][ARGV.size]
begin
  k::GONE
rescue NameError => e
  puts e.message
end

# the inherited one always there
class Shape; SIDES = 0; end
class Square < Shape; SIDES = 4 if ARGV.size > 0; end
p Square::SIDES, Square.const_get(:SIDES), defined?(Square::SIDES)
k = [Square, Shape][ARGV.size]
p k::SIDES
Square::SIDES = 4
p Square::SIDES, Shape::SIDES, k::SIDES, Square.constants
