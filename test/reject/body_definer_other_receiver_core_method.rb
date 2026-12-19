# A define_singleton_method in a method body on a module a constant names,
# of a method the module answers from the core classes (Module#name): it is
# defined from the start, so the call before the method runs would reach
# it, refused.
module Clip; end
def stub = Clip.define_singleton_method(:name) { "changed" }
p Clip.name
stub
p Clip.name
