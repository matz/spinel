require_relative "object_queries"

module Named; end
class Base; end
class Derived < Base
  include Named
end
class Stringy
  def to_str = "from to_str"
end

q = ObjectQueries
[+"a", "b".freeze, :c, 1, [1], [1].freeze, {}, nil, Derived.new, Derived.new.freeze].each do |v|
  p q.frozen_p(v)
end
[+"a", :c, 1, 1.5, [1], {}, nil, true, Derived.new].each { |v| p q.class_names(v) }
[[Derived, Base], [Base, Derived], [Base, Base], [Base, String], [Derived, Named], [Named, Derived],
 [Integer, Numeric], [EOFError, StandardError], [StandardError, EOFError], [FrozenError, RuntimeError]].each do |a, b|
  p q.inherited(a, b)
end
class Mixed; include Named; end
[[Derived.new, Base], [Derived.new, Named], [Base.new, Derived], [1, Numeric], [:a, Symbol], ["a", Comparable],
 [Mixed.new, Named]].each { |v, k| p q.kind_of(v, k) }
p q.string_type("x"), q.string_type(1), q.string_type(Stringy.new)
p q.interned(false), q.interned(true)
p q.constants
%i[end_of_file is_frozen].each do |m|
  q.public_send(m)
rescue StandardError => e
  p [e.class, e.message]
end
p q.instance(Derived.new, Derived), q.instance(Derived.new, Base), q.instance(Mixed.new, Named)
p q.instance(5, Integer), q.instance(5, Numeric), q.instance(nil, NilClass)
begin
  q.instance(5, 6)
rescue TypeError => e
  p e.message
end
p q.is_proc(proc { 1 }), q.is_proc(-> { 1 }), q.is_proc(5), q.is_proc(5.method(:+))

[nil, false, true, 17, -5, :sym, 1.5, Derived.new, [1], {}, +"str", Base].each do |value|
  p q.identity(value) == value.object_id
end
class IdentityOverride
  def object_id = -1
end
value = IdentityOverride.new
p q.identity(value) == value.__id__
p q.is_proc(proc { |a, b| a + b }.curry), q.is_proc(->(a, b) { a + b }.curry.(1))
class WeirdCmp
  def self.<=>(_other) = nil
  def self.==(_other) = false
end
class AlwaysEq
  def self.<=>(_other) = 0
  def self.==(_other) = true
end
p q.instance(WeirdCmp.new, WeirdCmp), q.instance(WeirdCmp.new, Base)
p q.instance(AlwaysEq.new, AlwaysEq), q.instance(AlwaysEq.new, Base)
