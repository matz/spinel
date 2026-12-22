# Set#merge takes any number of enumerables, so its arity is -1 and it
# merges each one in turn; with none it answers the set itself.
require "set"

p Set.new.method(:merge).arity
s = Set[1]
p s.merge([2]).to_a
p s.merge([3], 4..5).to_a
p s.merge.to_a
begin
  s.merge([6], 7)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
p s.to_a

# keywords are refused before the set changes; a Hash operand is positional
s = Set[0]
begin
  s.merge([1], x: 2)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
p s.to_a, s.merge({x: 2}).size
h = {}
p s.merge([3], **h).size, s.method(:merge).arity
