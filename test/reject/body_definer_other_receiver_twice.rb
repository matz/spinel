# Two define_singleton_methods of one name on a module a constant names,
# each in a method body: both are defined from the start, and the one that
# runs first would be lost to the other, refused.
module Clip; end
def one = Clip.define_singleton_method(:w) { 1 }
def two = Clip.define_singleton_method(:w) { 2 }
one
p Clip.w
two
p Clip.w
