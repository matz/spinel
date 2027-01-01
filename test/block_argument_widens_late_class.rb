# `&value(b)` converts what the value holds, though a later call alone gives it
# an object with a to_proc of its own, in a program where a class has one too.
class Conv
  def to_proc = proc { |*x| [:conv, x] }
end

class ClassConv
  def self.to_proc = proc { |*x| [:class, x] }
end

class Wrong
  def to_proc = 3
end

def value(b) = b
def own(a = 0) = block_given? ? [a, yield(1, 2)] : [a, :none]
def try = p((yield rescue [$!.class, $!.message]))

all = [Conv.new, ClassConv, :to_s, nil, 5, proc { |x| x }, Wrong.new, 5.method(:+)]
all.each { |b| try { [1, 2].map(&value(b)).to_a } }
all.each { |b| try { own(&value(b)) } }
all.each { |b| %i[own].each { |name| try { send(name, 3, &value(b)) } } }
%i[map then].each do |name|
  all.each { |b| try { r = [1, 2].send(name, &value(b)); r.is_a?(Enumerator) ? :enum : r } }
end

try { [1, 2].map(&value(Conv.new)) }
try { own(&value(Conv.new)) }
try { [1, 2].public_send(%i[map then][ARGV.size], *[], &value(Conv.new)) }
