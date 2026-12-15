# A delegator whose target can be a class, forwarding a name chosen at
# run time through method_missing: the send's arm for the class methods
# compiles Delegator.delegating_block, whose lambda runs with the class
# as self when it is called that way, and raises NoMethodError then.
require "delegate"
class Delegator
  def call_named(m) = method_missing(m)
end
a = SimpleDelegator.new([1, 2])
c = SimpleDelegator.new(String)
p a.call_named(ARGV[0] ? ARGV[0].to_sym : :size)
p c.call_named(:name)
l = Delegator.delegating_block(:size)
p l.lambda?
begin
  l.call
rescue NoMethodError => e
  puts e.message
end
