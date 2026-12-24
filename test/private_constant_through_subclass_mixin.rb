module M; A = :m; end
class P
  A = :p
  private_constant :A
end
class Q < P
  include M
end
p Q::A
