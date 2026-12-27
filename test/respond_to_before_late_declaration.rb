# A name declared after a call is not there for the call, with NilClass's own
# respond_to? in the program.
class NilClass
  def respond_to?(n, all = false) = n == :zz || super
end

x = ARGV.empty? ? nil : [1]
p x.respond_to?(:own), x.respond_to?(:to_a)

class NilClass
  def own = 1
  undef to_a
end
p x.respond_to?(:own), x.respond_to?(:to_a)
