# A computed send converts its block argument once, ahead of the method it
# picks, and an Enumerator's block takes the values the Enumerator yields.
class Tripler
  def initialize = @n = 0
  def to_proc
    @n += 1
    k = @n
    proc { |x| x * k }
  end
end

[Tripler.new, :pred].each do |z|
  %i[map].each { |nm| p [1, 2].send(nm, &z) }
end
one = Tripler.new
%i[map select].each { |nm| p [1, 2].send(nm, &one) }

double = proc { |x| x * 2 }
succ = proc { |x| x + 1 }
%i[map sum].each { |nm| p [1, 2].send(nm, &(double >> succ)) }

n = ARGV.size
%i[map each_entry].each do |nm|
  p [1, 2, 3, 4].each_slice(2).send(nm, &(n > 3 ? :to_s : proc { |z| z })).to_a
end
%i[map].each { |nm| p 6.times.each_cons(3).send(nm, &(n > 3 ? :to_s : ->(z) { z.sum })) }

# the send's receiver and arguments run once, ahead of the conversion, whatever
# methods the name may pick
class Own
  def own(a = 0) = yield(50 + a)
  def method_missing(n, *a, &b) = [n, a, b&.call(4)]
  def respond_to_missing?(*) = true
end
def said(x) = (print "arg "; x)
class Held
  def initialize(t) = @t = t
  def go(name) = [1, 2].send(name, &@t)
end
i = 0
[Tripler.new, :succ].each do |t|
  %i[own other].each { |nm| p Own.new.send(nm, i += 1, &t) }
  %i[map select].each { |nm| p said([1, 2]).send(nm, &t) }
  [nil, [1, 2]].each { |a| %i[map select].each { |nm| p said(a)&.send(nm, &t) } }
  p Held.new(t).go(:map), Held.new(t).go(:select)
end
p i, "open".size
