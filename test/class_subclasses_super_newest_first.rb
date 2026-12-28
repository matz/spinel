# Class#subclasses lists classes newest first, also through `super` in
# the class's own subclasses method, defined before every call.
class Sup
  def self.subclasses = super.map(&:name)
end
class U1 < Sup; end
class U2 < Sup; end
p Sup.subclasses
p ::Sup.subclasses
