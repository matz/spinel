# The definer runs before the guard under an alias, sent by a literal Symbol: the guard is left to the run. (CRuby prints false.)
class Object; def stubx(name) = define_singleton_method(name) { |*| true }; end
N = ARGV.empty? ? :method_defined? : :zz
class Object; alias_method :stub2, :stubx; end
Hash.public_send(:stub2, N)
class HW < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
end
p HW.new.respond_to?(:regular_update)
