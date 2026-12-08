# spinel: reject-subclass: an implicit conversion through to_hash of a value whose class only the run time knows, where the program redefines Float#to_hash, is not supported
# A boxed value's ** did not call a reopening's to_hash (TypeError where
# CRuby answers {h: 1}): refused at the **.
class Float
  def to_hash = {h: 1}
end
v = [1.5, "z"][0]
def g(**kw) = kw
p g(**v)
