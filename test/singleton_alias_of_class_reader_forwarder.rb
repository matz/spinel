# `class << self; alias_method :orig_inspect, :inspect` makes a class
# method that each subclass inherits answering with its own name, however
# the subclass is reached.
def y(v) = yield(v)
class D
  class << self
    alias_method :orig_inspect, :inspect
    alias orig_name name
    alias_method :orig_to_s, :to_s
  end
end
class E < D; end
F = Class.new(D)
p D.orig_inspect, y(E) { |v| v }.orig_inspect
p F.orig_name, y(F) { |v| v }.orig_to_s
p Class.new(D).orig_name
p [D, E].map { |c| c.orig_name }
p D.respond_to?(:orig_inspect), E.singleton_class.method_defined?(:orig_name)
p D.singleton_methods.sort
begin
  D.orig_inspect(1)
rescue ArgumentError => e
  p e.message
end
m = D.method(:orig_inspect)
p m.name, m.original_name, m.arity, m.owner, m.source_location, m.parameters
