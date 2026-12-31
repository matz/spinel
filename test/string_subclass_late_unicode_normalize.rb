# unicode_normalize defined in a class over String after a call of it: the
# earlier call runs String's.
class SNormalize < String; end
s = SNormalize.new("e\u0301")
p s.unicode_normalize.length
class SNormalize
  def unicode_normalize = :mine
end
p s.unicode_normalize
