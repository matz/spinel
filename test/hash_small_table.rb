h = Hash.new(:missing)
h[:first] = "one"
h[0] = :zero
h[:first] = "updated"
p h.delete(0), h[0], h.keys
h[nil] = :nil_key
12.times do |i|
  h[i * 16] = i
  p h.dup.keys if i < 4
end
p h.shift, h[nil]
p h.delete(48), h.delete(80)
h[48] = :again
p h.to_a
p h.merge(0 => :changed, :last => 1).to_a

[3, 7].each do |n|
  t = Hash.new(:absent)
  n.times { |i| t[i * 16] = :present }
  p t[1], t.delete(16), t[16]
  t[n * 16] = :extra
  p t.keys, t.dup.values
  p t.merge(:more => 1).keys
end

# an eql? that stores a key of its own leaves a free slot
class Storer
  def initialize(table, armed) = (@table, @armed = table, armed)
  def hash = 1
  def eql?(other)
    if @armed[0]
      @armed[0] = false
      @table[Object.new] = :nested
    end
    equal?(other)
  end
end
[2, 6].each do |fill|
  table = {}
  armed = [false]
  table[Storer.new(table, armed)] = 0
  (fill - 1).times { |i| table[i] = i }
  armed[0] = true
  table[Storer.new(table, armed)] = 1
  p table.size, table[:absent], table.key?(:other)
end
