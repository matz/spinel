module M; def self.allocate = :alloc; end
p((M.allocate rescue :rescued))
module N; end
class << N; def superclass = :n_sup; end
p((N.superclass rescue :rescued))
