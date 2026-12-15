# The definer runs before the guard through a method sent by a literal Symbol from another method. (CRuby prints false.)
class Object; def stubx(name) = define_singleton_method(name) { |*| true }; end
N = ARGV.empty? ? :method_defined? : :zz
class Object; def other(n) = stubx(n); end
def go = Hash.public_send(:other, N)
go
class HW < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)
end
p HW.new.respond_to?(:regular_update)
