# A define_singleton_method on a module a constant names, in a class method
# of that module itself: it is defined from the start, not when the method
# runs, so the module's own `w` would answer 2 before `stub` ran, refused.
module Clip
  def self.w = 1
  def self.stub = Clip.define_singleton_method(:w) { 2 }
end
p Clip.w
Clip.stub
p Clip.w
