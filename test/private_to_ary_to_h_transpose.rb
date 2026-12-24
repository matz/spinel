class P
  def initialize(a) = @a = a
  private def to_ary = @a
end
p [P.new([1, 2])].to_h rescue p $!.class
p [[1, 2], P.new([3, 4])].transpose rescue p $!.class
