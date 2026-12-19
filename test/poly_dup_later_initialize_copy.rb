# A dup or clone of a boxed object runs the initialize_copy its class has
# at that point: one a reopening further down defines does not run yet.
def id(v) = v

class Par
  attr_accessor :t
end

class Other
  attr_accessor :u
  def initialize_copy(o) = @u = :other_hook
end

chi = id(Par).new
p chi.dup.t
p chi.clone.t
o = [Other.new, chi][ARGV.size]
p o.dup.u

class Par
  def initialize_copy(o) = @t = [o.t, :hooked]
end

p chi.dup.t
p chi.clone.t
p o.dup.u
