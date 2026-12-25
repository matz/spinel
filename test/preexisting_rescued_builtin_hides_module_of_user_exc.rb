class First; def self.hi = "first-hi"; end
module Mod; end
class ME < StandardError; include Mod; end
def grab
  yield
rescue => e
  e
end
e = grab { Integer("zz") }
k = e.class
p k == ArgumentError
e2 = grab { raise ME, "mm" }
p e2.class.ancestors.include?(Mod)
p e2.class.include?(Mod)
