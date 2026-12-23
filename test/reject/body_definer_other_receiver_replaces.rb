# A define_singleton_method on a module a constant names, in a method body,
# that replaces the module's own method: the method is defined from the
# start, so the call before stub runs would reach the stub, refused.
module Clip
  def self.write(t) = "real #{t}"
end
def stub = Clip.define_singleton_method(:write) { |t| "stub #{t}" }
p Clip.write("a")
stub
p Clip.write("b")
