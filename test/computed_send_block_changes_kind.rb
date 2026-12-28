# The block of a computed send whose operand turns out to be of more than one kind
class T
  def one = yield(1)
  def each_five(&b) = [5, 6].each(&b)
end

def pick(i) = i > 0 ? :to_s : proc { |z| [z] }
def run(o, name, f) = o.send(name, &f)

t = proc { |z| z }
3.times { |i| p T.new.send([:one][0], &t); t = pick(i) }
p run(T.new, [:one][0], proc { |z| z }), run(T.new, [:one][0], pick(0)), run(T.new, [:one][0], pick(1))

class Holder
  attr_writer :f
  def initialize(f) = @f = f
  def either(o, name) = o.send(name, &(@f || proc { |z| [z] }))
  def held(o, name) = o.send(name, &@f)
end
p Holder.new(nil).either(T.new, [:one][0]), Holder.new(:to_s).either(T.new, [:one][0])
h = Holder.new(:to_s)
p h.held(T.new, [:one][0]), h.held([1, 2], [:map][0])
h.f = pick(0)
p h.held(T.new, [:one][0]), h.held([1, 2], [:map][0])

# nil is no block, which the method hands on
[:each_five].each { |n| [nil, proc { |z| z }].each { |b| p T.new.send(n, &b).class } }

# a local's splat keeps its count
class Missing
  def method_missing(name, *a, **k) = [name, a, k]
  def respond_to_missing?(name, all = false) = true
end
a = [7, 8]
[:gsub, :first].each { |n| p Missing.new.send(n, *a), Missing.new.send(n, *a, 9), Missing.new.send(n, *a, k: 5) }
[:sum].each { |n| [T].each { |r| p((r.send(n, *a, 3) rescue $!.class)) } }

# a receiver whose classes are told only once every method is typed still reaches its method_missing, and each
# operand runs once, whatever the block converts to
class Named
  def initialize(n) = @n = n
  def to_proc = (puts "to_proc"; n = @n; proc { |z| [n, z] })
end
def said(x) = (puts "said #{x.class}"; x)
p said(T.new).class, said(nil)
[proc { |z| z }, Named.new(1), :to_s, nil].each do |f|
  [:one, :other].each do |n|
    p((said(T.new).send(n, &f) rescue $!.class)) unless f.nil?
    p said(Missing.new).send(n, said(2), &f)
    p said(nil)&.send(n, said(3), &f)
    p((said([T.new, Missing.new][n == :one ? 0 : 1])&.send(n, *[], &f) rescue $!.class)) unless f.nil?
  end
end
