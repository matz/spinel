# respond_to? on a class or module literal with a name only the run knows
# (a hook's parameter, a Symbol from a list) was refused ("unsupported call"),
# and on Kernel left to the unrouted gap (NotImplementedError); a boxed
# Kernel value answered Class's `new` and not its module functions (puts).
module Helpers
  def self.helper_a = 1
  def mixed = 2
end
class Base
  def self.hook = 1
  def inst = 3
  def self.added(name)
    [Kernel.respond_to?(name), Helpers.respond_to?(name), Base.respond_to?(name)]
  end
end
%i[hook inst helper_a mixed puts format open raise lambda class name new nope ancestors].each do |n|
  puts "#{n}: #{Base.added(n).inspect}"
end
k = [Base, Helpers, Kernel].sample
ks = [Base, Helpers, Kernel]
%i[hook puts new mixed].each { |n| puts "#{n}: #{ks.map { |c| c.respond_to?(n) }.inspect} #{[true, false].include?(k.respond_to?(n))}" }
# (a builtin module with no run-time id of its own -- GC, ObjectSpace,
# Marshal -- is a class value by name: none of Class's own methods)
ms = [GC, ObjectSpace, Marshal, Comparable]
%i[new allocate superclass name].each { |n| puts "#{n}: #{ms.map { |m| m.respond_to?(n) }.inspect}" }
