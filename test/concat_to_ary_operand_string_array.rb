class Src; def initialize(arr); @arr = arr; end; def to_ary; @arr; end; end
p [1].concat(Src.new([2]), [3])
p ["a"].concat(Src.new(["b"]), ["c"])
