class A
  attr_accessor :t
  def initialize_copy(o) = @t = :copy
  def initialize_dup(o) = (super; @t = :idup)
  def initialize_clone(o, freeze: nil) = (super; @t = :iclone)
end
a = A.new
p a.dup.t, a.clone.t
