# spinel: int64
# An Integer's upto or downto whose limit lies past the machine word walks
# on past it into Bignums under --int-overflow=promote, as CRuby does.

x = []
9223372036854775806.upto(9223372036854775808) { |i| x << i }
p x

y = []
-9223372036854775807.downto(-9223372036854775809) { |i| y << i }
p y

# a block without a parameter counts every round
n = 0
9223372036854775805.upto(9223372036854775809) { n += 1 }
puts n

# break leaves the walk, next goes on to the following value
z = []
9223372036854775806.upto(9223372036854775812) do |i|
  next if i == 9223372036854775808
  z << i
  break if i > 9223372036854775809
end
p z

# a limit behind the counter walks nothing
w = []
5.upto(-9223372036854775809) { |i| w << i }
p w
