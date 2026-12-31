# spinel: reject-unsupported: unsupported call
# A blank slate has BasicObject's __send__ alone: send is no method of it (a NoMethodError in CRuby).
class Blank < BasicObject
  def value = 1
  def go = send(:send, :value)
end
p Blank.new.go
