# A call on a local holding class values reaches the class-side method_missing
# of the classes that lack the name, and the class method of the rest.
class A
  def self.saved(x) = [:a, x]
end
class Other
  def self.method_missing(name, *args, &blk) = [:other, name, args, blk ? blk.call : nil]
end
class Third < Other; end
module Mod
  def self.method_missing(name, *args) = [:mod, name, args]
end
def arg
  puts :arg
  5
end
def call(k)
  p k.saved(arg)
  p k.saved(1) { :blk }
end
[A, Other, Third, Mod].each { |k| call(k) }
x = [A, 1].last
begin
  p x.saved(2)
rescue NoMethodError => e
  p e.message
end
y = Third
p y.saved(7, 8)
