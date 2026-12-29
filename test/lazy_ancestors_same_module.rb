# A module that Enumerator and Enumerator::Lazy both include: once in Lazy's
# ancestors where Enumerator had it first, twice where Lazy did.
module M; end
module N; end
z = [1].lazy
class Enumerator
  include M
end
class Enumerator::Lazy
  include M
  include N
end
class Enumerator
  include N
end
p z.class.ancestors.take(6), Enumerator.ancestors.take(4)
p M === z, N === z, M === [1].each, z.class.superclass
