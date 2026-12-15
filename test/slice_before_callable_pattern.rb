# slice_before(pat) and slice_after(pat) with a Proc, a lambda, a Method or
# a curried Proc for the pattern ask `pat === element`, the call of it.
pr = proc { |x| x % 3 == 0 }
lm = ->(x) { x.even? }
a = [1, 2, 3, 4, 5, 6, 7]
p a.slice_before(pr).to_a
p a.slice_after(lm).to_a
p (1..7).slice_before(pr).to_a
p (1..7).slice_after(lm).to_a
h = { a: 1, b: 2, c: 3 }
p h.slice_before(proc { |k, v| v == 2 }).to_a
p h.slice_after(proc { |(k, v)| v == 2 }).to_a
def ev(x) = x.even?
p a.slice_before(method(:ev)).to_a
p a.slice_after(method(:ev)).to_a
p a.each_slice(2).slice_before(proc { |x, y| x == 3 }).to_a
e = a.slice_before(pr)
p e.class, e.size
p e.next
p %w[a b C d].slice_before(->(s) { s == s.upcase }).to_a
p a.slice_before(:odd?.to_proc).to_a
pairs = [[1, 2], [3, 4], [5, 6]]
p pairs.slice_before(proc { |x, y| x == 3 }).to_a
begin
  p pairs.slice_before(->(x, y) { x == 3 }).to_a
rescue ArgumentError => ex
  p ex.message
end
p a.slice_before(pr.curry).to_a

# other receivers and holders of the pattern
require "set"
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
PAT = ->(x) { x > 2 }
class Cut
  def initialize = @p = proc { |x| x.odd? }
  def run(a) = a.slice_after(@p).to_a
end
p Bag.new(1, 2, 3, 4, 5, 6).slice_before(pr).to_a
p Bag.new(1, 2, 3, 4, 5, 6).slice_after(pr).to_a
p Set[1, 2, 3, 4].slice_before(PAT).to_a
p Cut.new.run([1, 2, 3, 4])
S = Struct.new(:a, :b, :c)
p S.new(1, 3, 5).slice_before(pr).to_a
p (1..6).each_slice(2).slice_after(proc { |x, y| y == 4 }).to_a
n = 0
cnt = proc { |x| n += 1; x == 3 }
[1, 2, 3, 4].slice_before(cnt).each { |g| p g }
p n
e = [1, 2, 3, 4, 5, 6].slice_before(pr)
p e.inspect.sub(/0x\h+/, "XX").sub(/Proc:XX.*?>/, "Proc>")

# the pattern form's Enumerator and its each
n = 0
cnt = proc { |x| n += 1; x == 3 }
[1, 2, 3, 4].slice_before(cnt).each { |g| p g }
p n
e = [1, 2, 3, 4, 5, 6].slice_before(pr)
p e.inspect.sub(/0x\h+/, "XX").sub(/Proc:XX.*?>/, "Proc>")
p [3, 4, 5].slice_before(4).to_a
p [3, "a", 5].slice_before(String).to_a
p [3, "a", 5].slice_after(String).to_a
p [3, 4, 5, 6].slice_after(4..5).to_a
[3, 4, 5].slice_before(4).each { |g| p g }
[3, 4, 5].slice_after(4).each { |g| p g }
(1..5).slice_before(3).each { |g| p g }
{ a: 1, b: 2 }.slice_before([:b, 2]).each { |g| p g }
