# A module that a class reaches by two extends stays where it went in first, whatever a superclass extends later, and an alias in a module keeps the module's place
module N; def tag; "N"; end; end
module M; include N; end
class Root; def self.tag; "Root"; end; end
class Kid < Root; extend M; end
p Kid.tag
Root.extend N
p Kid.tag

module N2; def original; "N"; end; end
module M2
  include N2
  alias_method :tag, :original
end
class Root2
  extend N2
  def self.tag; "Root"; end
end
class Kid2 < Root2; extend M2; end
p Kid2.tag
