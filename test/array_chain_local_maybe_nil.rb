# Array#chain on an empty-literal local a later line may set to nil.
a = []
p a.chain.to_a
a = nil if ARGV.size > 99
b = [1, 2]
p b.chain([3]).to_a
b = nil if ARGV.size > 99
c = nil
c = [5] if ARGV.size < 99
p c.chain.to_a
d = []
d = nil if ARGV.size < 99
begin
  d.chain
rescue NoMethodError => e
  p e.message
end
