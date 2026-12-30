# spinel: defer-refusals
# A statement refused inside a call on a boxed value that may be ENV (read
# through the environment, each such call marked while it is emitted) leaves
# the call around it marked: the refusal left the inner call's mark behind,
# and the compiler emitted the outer call without end.
module M1; def hi = "hi1"; end
class Node; def name = "n"; end
def pick(n)
  case n
  when 0 then ENV
  when 1 then { "k" => [M1] }
  when 2 then { "n" => { "a" => 1 } }
  else [["k", 3]]
  end
end
def outer(h, node)
  h.map do |klass, list|
    if klass == "never"
      list.fetch(node.extend(M1))
    end
    klass.to_s
  end
end
[1, 2, 3].each { |i| p outer(pick(i), Node.new) }
ENV["SPX_DEFER"] = "1"
p outer(pick(0), Node.new).include?("SPX_DEFER")
