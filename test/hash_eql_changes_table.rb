# An eql? that changes its Hash moves the entries under the probe that called it.
class Key
  attr_reader :id
  def initialize(id, &change) = (@id, @change = id, change)
  def hash = 1
  def eql?(other)
    change, @change = @change, nil
    change&.call
    other.is_a?(Key) && id == other.id
  end
end

def table(entries)
  t = {}
  t[Key.new(1)] = "one"
  entries.times { |i| t[i * 16] = i }
  t
end

def sound(t) = t.all? { |k, v| t.key?(k) && t[k] == v }

changes = {
  store: ->(t) { t[:seen] = true },
  many: ->(t) { 20.times { |i| t["s#{i}"] = i } },
  delete: ->(t) { t.delete(0) },
  clear: ->(t) { t.clear },
  refill: ->(t) { t.clear; t[Key.new(3)] = "three" },
  rehash: ->(t) { t.rehash },
}
changes.each do |name, change|
  [1, 2, 3, 6, 7, 15].each do |n|
    t = table(n)
    k = Key.new(2) { change.call(t) }
    t[k] = "two"
    r = [t.size, t[k], t.key?(k), sound(t)]
    t = table(n)
    r << t[Key.new(2) { change.call(t) }] << t.size << sound(t)
    t = table(n)
    r << t.key?(Key.new(2) { change.call(t) }) << t.size << sound(t)
    t = table(n)
    r << t.delete(Key.new(2) { change.call(t) }) << t.size << sound(t)
    puts "#{name} #{n}: #{r}"
  end
end

# the key is there, and moves before the store
[3, 7].each do |n|
  t = table(n)
  t[Key.new(1) { t[:seen] = true }] = "uno"
  p t.size, t.values.first, t[Key.new(1) { t[:more] = true }], sound(t)
end

# an eql? that stores a new key at each call ends
class Grower
  def initialize(table) = @table = table
  def hash = 1
  def eql?(other)
    @table[@table.size + 100] = 0 if @table.size < 5000
    equal?(other)
  end
end
t = {}
t[Grower.new(t)] = 1
k = Grower.new(t)
t[k] = 2
p t.size < 100, t[k], t.key?(k)

# an eql? that is true of an entry that it takes out
class Taker
  def initialize(&change) = @change = change
  def hash = 1
  def eql?(other)
    @change&.call(other)
    true
  end
end
takers = {
  clear: ->(t, k) { t.clear },
  delete: ->(t, k) { t.delete_if { |x, _| x.equal?(k) } },
  shift: ->(t, k) { t.shift },
}
takers.each do |name, change|
  reads = [->(t, k) { t[k] }, ->(t, k) { t.key?(k) }, ->(t, k) { t.values_at(k) }, ->(t, k) { t.slice(k).size }]
  p [name, reads.map do |read|
    t = { Taker.new => "one" * 9 }
    t[:a] = 1
    [read.call(t, Taker.new { |k| change.call(t, k) }), t.size]
  end]
end
