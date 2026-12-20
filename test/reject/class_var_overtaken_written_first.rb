# spinel: reject-unsupported: class variable @@x of C is overtaken by M
# C writes @@x before it includes M, so the write makes C's own @@x; M's is
# a second one up C's ancestors, and CRuby raises RuntimeError at the read.
class C
  @@x = 1
end
module M
  @@x = 2
end
class C
  include M
  def self.get = @@x
end
p C.get
