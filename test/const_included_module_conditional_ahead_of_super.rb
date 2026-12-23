# A module assigns a constant under a condition the run decides; a class
# includes it, and its superclass holds a constant of the same name: once
# the assignment has run the module's is found first, else the superclass's.
module A
  X = :a if ARGV.empty?
end
module B
  unless ARGV.empty? then Y = :b end
end
class Base; X = :base; Y = :base_y; end
class K < Base; include A; include B; end
p K::X, K.const_get(:X)
p K::Y, K.const_get(:Y)
