# A define_singleton_method on a module a constant names, in a method body,
# with a Method for its body: the method is defined from the start and takes
# none of the Method's parameters, refused.
module Clip
  def self.write(t) = "real #{t}"
end
def restore(orig) = Clip.define_singleton_method(:write2, &orig)
restore(Clip.method(:write))
p Clip.write2("a")
