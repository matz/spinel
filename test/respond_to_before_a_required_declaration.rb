# A name a required file declares after a call is not there for the call, with
# NilClass's own respond_to? in the program.
class NilClass
  def respond_to?(n, all = false) = n == :zz || super
end

x = [nil, 1].first
p x.respond_to?(:own)
require_relative "fixtures/respond_to_declared_late/lib"
p x.respond_to?(:own)
NilClass.send(:define_method, :sent) { 1 }
p x.respond_to?(:own)
