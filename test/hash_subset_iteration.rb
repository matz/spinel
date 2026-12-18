class CompareEntry
  def initialize(owner, key)
    @owner = owner
    @key = key
  end
  def ==(other)
    @key[0] = 2
    @owner.rehash
    true
  end
end
a = {}
key = [1]
a[:first] = CompareEntry.new(a, key)
a[key] = :wrong
b = {first: 1, [2] => :right}
begin
  p a <= b
rescue RuntimeError => e
  puts e.message
end
a.rehash
p a[[2]]
