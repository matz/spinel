# The mark is asked for after the arguments, which may set it; each is evaluated once, in order. An extend is a
# receiver or an argument of a call, and no local of the program shares a name with a temporary.
module M
  def hi = size + 40
  def two(a, b) = [a, b, size]
end
class C
  def initialize = @h = {}
  def act(n)
    puts n
    @h.extend(M)
    n
  end
  def run = @h.two(act(1), act(2))
end
p C.new.run
g = { a: 1 }
f = proc { g.extend(M); true }
p g.respond_to?(:hi, f.call), g.respond_to?(:hi, (puts "x"; false))
p({ a: 1 }.extend(M).hi)
h = { a: 1 }
p h.two(h.extend(M).hi, 1)
def names(__cx0_r0, __cx0_e0) = [__cx0_r0, __cx0_e0]
p names(1, 2)
a = (Array).new(2, 0)
a.extend(M)
p a.hi
n = { a: 1 }
n = nil if ARGV.empty?
n&.extend(M)
p n&.hi
m = { a: 1 }
m = nil if ARGV.empty?
begin
  m.extend(M)
rescue NotImplementedError
  # (CRuby extends nil; refused here when it runs)
end
