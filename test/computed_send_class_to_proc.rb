# A send by a run-time name whose block argument is an object with a to_proc
# of its own: a class, a module, an instance, a Method. The object is
# converted once, whatever the send's name and arguments come from.
class ToProcClass
  def self.to_proc = proc { |x| [:class, x] }
end

module ToProcModule
  def self.to_proc = proc { |x| [:module, x] }
end

class ToProcObject
  def to_proc = proc { |x| [:object, x] }
end

class Yielder
  def one(*a, **k) = [a, k, yield(1)]
end

def by_name(n, t) = Yielder.new.send(n, 2, &t)

n = %i[one][ARGV.size]
[ToProcClass, ToProcModule, ToProcObject.new, :to_s, proc { |x| x }].each { |t| p by_name(n, t) }
def by_class(n, t) = Yielder.new.send(n, &t)
p by_class(n, ToProcClass), by_class(n, ToProcModule)

# the name is the first of a splatted list
list = [:one, 5]
[ToProcObject.new, :to_s].each do |t|
  p Yielder.new.send(*list, &t)
  p Yielder.new.public_send(*list, z: 1, &t)
  p [1, 2].send(*[:first, 1], &t)
end
name = [:one]
options = { q: 2 }
[proc { |x| x }, :to_s].each { |t| p Yielder.new.send(*name, **options, &t) }

class Holder
  def initialize = @list = [:one, 8, 9]
  def go(o, t) = o.send(*@list, &t)
end
[ToProcObject.new, :to_s].each { |t| p Holder.new.go(Yielder.new, t) }

# a method_missing takes the splatted list's name and the converted block
class Answers
  def method_missing(n, *a, **k, &b) = [n, a, k, b&.call(3)]
end
[ToProcObject.new, :to_s].each do |t|
  p Answers.new.send(*list, &t)
  p Answers.new.send(*[:other, 1, 2], w: 3, &t)
end
