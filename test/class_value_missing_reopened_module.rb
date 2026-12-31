# A method_missing in a reopened Module answers a missing call on every class
# and module value, beside a class whose instances have a method_missing of
# their own: a class's own class-side one comes first.
class Inst
  def method_missing(n, *a) = [:inst, n, a]
  def respond_to_missing?(n, p = false) = true
end
class Own
  def self.method_missing(n, *a) = [:own, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
class Module
  def method_missing(n, *a) = [:module, name, n, a]
end
class A; end
class B < A; end
module Mo; end

def pick(i) = [A, 5, Inst.new, String, Mo, Own, "s", nil, B, StandardError][i]
def ask(i)
  p pick(i).zork(i)
rescue NoMethodError => e
  puts e.message
end
10.times { |i| ask(i) }
