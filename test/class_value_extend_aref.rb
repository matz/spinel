# A module that Array or Hash extends answers [] after the builtin
# Array.[] and Hash.[], so a class value indexed with [] keeps the builtin.
module M
  def [](*a) = "M #{a.inspect}"
end
class Array
  extend M
end
class Hash
  class << self
    include M
  end
end
ks = [Array, Hash]
ks.each { |k| p k[1, 2] }
