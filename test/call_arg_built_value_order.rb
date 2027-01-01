# An argument built of a variable's value is built before a later argument
# assigns the variable.
def three(a, b, c) = [a, b, c]
def rest(*a, **k) = [a, k]

class Taker
  def take(a, b, c) = [a, b, c]
end

class Other
  def take(a, b, c) = [c, b, a]
end

class Missing
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(*) = true
end

class Holder
  def initialize = @n = 1
  def read = three([@n], @n += 1, "#{@n}")
  def hash = three({ n: @n }, @n += 1, @n)
end

def locals(taker, either)
  v = 1
  p three([v], v += 1, v)
  p three({ v => v }, v += 1, v)
  p three("<#{v}>", v += 1, v)
  p three(v..9, v += 1, v)
  p three((v ? v : 0), v = 7, v)
  p three([[v, 2]], [1].each { v = 8 }, v)
  p rest([v], v += 1, k: v)
  p rest([v], k: (v = 20))
  p taker.take([v], v += 1, v)
  p either.take([v], v += 1, v)
  p taker.public_send(:take, { k: v }, v += 1, v)
  p Missing.new.zork({ v => v }, v += 1, v)
  p ->(a, b) { [a, b] }.call([v], v = 30)
  p [].push([v], v += 1, v)
end

def boxed
  v = 1
  p three({ v => v }, v += 1, v)
  p Missing.new.zork({ v => v }, v += 1, v)
  begin
    raise "m"
  rescue => v
    p v.message
  end
end

$g = 1
locals(Taker.new, [Taker.new, Other.new][ARGV.size])
boxed
p Holder.new.read, Holder.new.hash
p three([$g], $g += 1, [$g])
s = +"a"
p three([s], s = "b", s)

# a literal that runs code, beside a receiver that does
@v = 1
p three([@v], (@v = 2), 0) + [[@v], (@v = 3)]
def bump = (@v += 1; [@v])
@v = 1
p bump + [[@v], (@v = 9)]
@v = 1
p bump.zip([[@v], (@v = 9)])
def said(x) = (puts "said #{x}"; x)
p said([1]) + [said(2), said(3)]
