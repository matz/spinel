# A top-level `Impl ||= Base` that nothing else writes names Base: is_a? and instance_of? take it.
class Base; end
class Sub < Base; end
Impl ||= Base
o = Base.new
s = Sub.new
p o.is_a?(Impl), s.is_a?(Impl), s.kind_of?(Impl), o.instance_of?(Impl), s.instance_of?(Impl), 1.is_a?(Impl)
case s
when Impl then p :hit
else p :miss
end
p Impl === o, Impl, Impl.name, Impl.new.class
x = [o, 1, "s"]
p x.map { |v| v.is_a?(Impl) }
Kept = Base
p o.is_a?(Kept), o.instance_of?(Kept)

# a read ahead of the write keeps the old reading
p defined?(Ahead)
Ahead ||= Base
p defined?(Ahead), Ahead

# a call on the name that no class method takes leaves it as before: it raises at run time
Bare ||= Base
begin; Bare.members; rescue NoMethodError => e; puts e.message; end

# a constant CRuby binds itself is not made a plain write
ARGV ||= Base
RUBY_VERSION ||= Base
p ARGV.respond_to?(:zork), RUBY_VERSION.is_a?(Integer)

# a read in a required file ahead of the write counts as one
require_relative "fixtures/const_or_write_read_first/early"
Early ||= Base
p Early

# another object's singleton `members` does not make a plain class answer it
module Other; def self.members = [1]; end
Plain ||= Base
begin; p Plain.members; rescue NoMethodError => e; p e.name; end
p Other.members
