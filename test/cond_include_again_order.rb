module M; def tag = :m; end
module N; def tag = :n; end
class K
  include M if ARGV.size > 3
  include N
  include M
end
p K.new.tag
module P; def ptag = :p; end
module Q; prepend P; def ptag = :q; end
class E
  include Q if ARGV.size > 3
end
p((E.new.ptag rescue $!.class))
p E.ancestors.include?(P)
