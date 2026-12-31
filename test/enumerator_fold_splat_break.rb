# inject(*a) on an Enumerator, by a block that breaks: the count is the list's at run time.
def fold(*a) = [3, 1, 2].each.inject(*a) { |x, y| break [:out, x] if y == 2; x + y }
p fold
p fold(10)
begin
  fold(1, 2, 3)
rescue ArgumentError => e
  puts e.message
end

def reduced(*a) = [3, 1, 2].each_with_index.reduce(*a) { |x, y| break x if y == [2, 2]; [x, y] }
p reduced
p reduced(0)

# an endless one ends where the block breaks
def endless(*a) = (1..).each.inject(*a) { |x, y| break x if x > 50; x + y }
p endless
p endless(100)
def held(*a)
  e = (1..).each
  e.inject(*a) { |x, y| break x if x > 50; x + y }
end
p held
p held(100)

GEN = Enumerator.new { |y| y << 1; y << 2; puts "between"; y << 3 }
def made(*a) = GEN.inject(*a) { |x, y| break [x] if y == 2; x + y }
p made
p made(5)

# with no break, and with an operator
def plain(*a) = [3, 1, 2].each.inject(*a) { |x, y| x * y }
p plain
p plain(10)
def named(*a) = [3, 1, 2].each.inject(*a)
p named(:+)
p named(10, :+)

# nothing is read past the break
READ = Enumerator.new { |y| y << 1; y << 2; puts "read on"; y << 3 }
def stopped(*a) = READ.reduce(*a) { |x, y| break [x, y] if y == 2; x + y }
p stopped
p stopped(5)
def summed(*a) = READ.sum(*a) { |x| break [:sum, x] if x == 2; x }
p summed(10)
def zipped(*a) = READ.zip(*a) { |x| break [:zip, x[0]] if x[0] == 2 }
p zipped([4, 5, 6])

# the receiver and the list run once each, and a nil receiver runs no list
def list
  puts "list"
  [10]
end
def safe(e) = e&.inject(*list) { |x, y| x + y }
p safe([1, 2])
p safe([1, 2].each)
p safe(nil)
