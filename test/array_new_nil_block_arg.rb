# Array.new with a `&` value typed nil passes no block: it builds as with
# none, and the operand still runs, after the arguments and ahead of the
# size check.

# n nils
def nils(n) = Array.new(n, &(puts("x"); nil))
p nils(2)
p nils(0)

# n copies of a fill
def fill(n, v) = Array.new(n, v, &(puts("y"); nil))
p fill(3, 7)
p fill(2, "s")
# (a fill the caller made, rooted across the operand's allocation)
p fill(2, "ab" * 2)

# no argument
def none = Array.new(&(puts("z"); nil))
p none

# a copy of an Array
def copy(a) = Array.new(a, &(puts("c"); nil))
p copy([1, 2])
p copy([])

# a boxed argument decided at run time: an Array copies, an Integer sizes
def boxed(v) = Array.new(v, &(puts("b"); nil))
p boxed([:q, :r])
p boxed(1)

# puts alone answers nil
def bare(n) = Array.new(n, &puts("w"))
p bare(1)

# the size is checked after the operand ran
def negative(n) = Array.new(n, &(puts("neg"); nil))
begin
  negative(-1)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

def negative_fill(n) = Array.new(n, 0, &(puts("negf"); nil))
begin
  negative_fill(-2)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

# the value dropped: the operand still runs
def dropped(n)
  Array.new(n, &(puts("dropped"); nil))
  :done
end
p dropped(3)

# a literal nil, and a block as before
def lit_nil(n) = Array.new(n, &nil)
p lit_nil(2)

def with_block(n) = Array.new(n) { |i| i * i }
p with_block(3)

# a count Array.new refuses is checked as the bare call's, after the operand
def three(n) = Array.new(n, 1, 2, &(puts("three"); nil))
begin
  three(1)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

# a size that converts converts after the operand ran
def conv(n) = Array.new(n, &(puts("conv"); nil))
begin
  conv(nil)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
begin
  conv("x")
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
p conv(2.7)

def conv_fill(n) = Array.new(n, :f, &(puts("conv_fill"); nil))
begin
  conv_fill(nil)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
p conv_fill(2)

# the scoped constant
def scoped(n) = ::Array.new(n, 4, &(puts("scoped"); nil))
p scoped(2)

def scoped_copy(a) = ::Array.new(a, &(puts("scoped_copy"); nil))
p scoped_copy([5, 6])

# another builtin whose count differs with a block: the bare call's
def fill_nil(a) = a.fill(&(puts("fill"); nil))
begin
  fill_nil([1])
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
