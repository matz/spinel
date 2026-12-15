# The definer runs before the guard through a method that a public_send of a literal Symbol calls. (CRuby prints false.)
class Object; def stubx(name) = define_singleton_method(name) { |*| true }; end
N = ARGV.empty? ? :method_defined? : :zz
class Object; def other(n) = stubx(n); end
Hash.public_send(:other, N)
class HW < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
end
p HW.new.respond_to?(:regular_update)
