# A class-side define_singleton_method of an unrelated class's own does not
# answer the module's call: the module's define_singleton_method in a method
# body still replaces its class method from the start, refused.
class Other
  def self.define_singleton_method(n, &b) = "other #{n}"
end
module Clip; def self.w = 1; end
def stub = Clip.define_singleton_method(:w) { 2 }
p Clip.w
stub
p Clip.w
