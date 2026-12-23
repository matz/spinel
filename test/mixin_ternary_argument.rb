# include(c ? M : N) in a class or module body runs as the if/else form does
module M
  def m = "M"
end
module N
  def m = "N"
end
module O
  def m = "O"
end
ON = ENV["SPINEL_NO_SUCH_VAR"].nil?
OFF = !ON
$asked = 0
def pick = ($asked += 1) > 0
class K
  include(ON ? M : N)
end
class L
  include !ON ? M : N
end
class P
  include((OFF ? M : OFF ? N : O))
end
class Q
  include(pick ? M : N)
end
module T
  class K
    include(ON ? M : N)
  end
  class L
    include(OFF ? M : N)
  end
end
class E
  extend(ON ? M : N)
end
module U
  include(OFF ? M : N)
end
class V
  include U
end
p K.new.m, L.new.m, P.new.m, Q.new.m, T::K.new.m, T::L.new.m, E.m, V.new.m
p K.include?(M), K.include?(N), L.include?(N), P.include?(O), $asked
