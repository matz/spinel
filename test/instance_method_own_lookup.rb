# A class that answers instance_method itself, or gets one from a module: the
# method it saves is that answer, not Object's.
class Looks
  def self.instance_method(name) = [:mine, name]
  OLD = self.instance_method(:inspect)
  BARE = instance_method(:to_s)
end
p Looks::OLD, Looks::BARE
module Lookup
  def instance_method(name) = [:module, name]
end
class Extended
  extend Lookup
  OLD = instance_method(:inspect)
end
p Extended::OLD
