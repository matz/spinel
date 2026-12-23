# The alias and its original have distinct callees but share one definition.
class Sample
  def original = [__method__, __callee__, 1]
  def self.snapshot
    alias_method :copied, :original
  end
end

s = Sample.new
Sample.snapshot
old = s.method(:copied)
source = s.method(:original)
saved = Sample.instance_method(:copied)
p old.name, old.original_name, old.call
p old == source, old.eql?(source), old.hash == source.hash, {old => 42}[source]
p saved == old.unbind, saved == Sample.instance_method(:original), saved.bind(s) == source
p [old].first.original_name, saved.original_name, saved.bind_call(s)

class Sample
  def original = [__method__, __callee__, 2]
end
p old == s.method(:copied), old == s.method(:original)
Sample.snapshot
fresh = s.method(:copied)
p old == fresh, fresh == s.method(:original)
p saved == Sample.instance_method(:copied), saved.bind_call(s), fresh.call
