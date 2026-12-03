# A method called with an Array and with an Array subclass that overrides
# the call's name runs the subclass's method for the subclass instance;
# a subclass without its own method keeps Array's.

class Shortlist < Array
  def select(&block) = super(&block).take(1)
  def map(&block) = super(&block).reverse
  def each_index(&block)
    puts "own each_index"
    super(&block)
  end
  def to_a = [:own_to_a]
  def [](i) = i.is_a?(Integer) ? super(i) * 100 : :own_index
end

class Loud < Array
  def each(&block)
    puts "own each"
    super(&block)
  end
end

class Plain < Array
end

def count(pool) = pool.select { |x| x > 0 }.size
def doubled(pool) = pool.map { |x| x * 2 }
def kept(pool) = pool.reject { |x| x > 1 }
def indices(pool)
  r = []
  pool.each_index { |i| r << i }
  r
end
def walk(pool)
  r = 0
  pool.each { |x| r += x }
  r
end
def arr(pool) = pool.to_a
def look(pool, i) = pool[i]

p count([1, 2])
p count(Shortlist.new([1, 2]))
p count(Plain.new([1, 2, 3]))
p doubled([1, 2])
p doubled(Shortlist.new([1, 2]))
p doubled(Plain.new([3, 4]))
p kept([1, 2])
p kept(Shortlist.new([1, 2]))
p indices([5, 6])
p indices(Shortlist.new([5, 6, 7]))
p indices(Plain.new([5]))
p walk([1, 2])
p walk(Loud.new([1, 2, 3]))
p walk(Plain.new([4]))
p walk(1..4)
p arr([1, 2])
p arr(Shortlist.new([1, 2]))
p arr(Plain.new([3]))
p look([1, 2], 1)
p look(Shortlist.new([1, 2]), 1)
p look(Shortlist.new([1, 2]), "x")
p look(Plain.new([7, 8]), 0)
