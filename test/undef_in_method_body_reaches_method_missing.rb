# A call in a method body defined after an undef of the name reaches
# method_missing, as CRuby: the method runs only after its def, where the
# undef is in force, and nothing defines the name again later.
class Own
  def hi = 1
  undef hi
  def method_missing(*) = :mm
  def go = hi
  def go2 = self.hi
end
p Own.new.go
p Own.new.go2

class Base
  def hi = 1
end
class Sub < Base
  undef hi
  def method_missing(n, *) = [:sub, n]
  def go = hi
end
p Sub.new.go

# A body defined before the undef runs the method until the undef, then the hook.
class Early
  def hi = 1
  def method_missing(n, *) = [:early, n]
  def go = hi
end
p Early.new.go
class Early
  undef hi
end
p Early.new.go

# A later def of the name brings the method back.
class Back
  def hi = 1
  undef hi
  def method_missing(n, *) = [:back, n]
  def go = hi
end
class Back
  def hi = 2
end
p Back.new.go

# No method_missing: NoMethodError.
class Plain
  def hi = 1
  undef hi
  def go = hi
end
begin
  Plain.new.go
rescue NameError => e
  puts e.class
end

# A def that a later remove_method takes away answers the calls in between,
# though the ancestor's undef is in force at the def and again at the end.
class Anc
  def hi = 1
  undef hi
end
class Mid < Anc
  def method_missing(n, *) = [:mid, n]
  def go = hi
end
class Mid
  def hi = 2
end
p Mid.new.go
class Mid
  remove_method :hi
end
p Mid.new.go

# ...and so does a module's def on the chain, until the module removes it.
module Lend
end
class Mid2 < Anc
  include Lend
  def method_missing(n, *) = [:mid2, n]
  def go = hi
end
module Lend
  def hi = 3
end
p Mid2.new.go
module Lend
  remove_method :hi
end
p Mid2.new.go

# A module another class mixes in leaves the undef in force.
class Own3
  def hi = 1
  undef hi
  def method_missing(n, *) = [:own3, n]
  def go = hi
end
module Other
  def hi = 4
end
class Sib < Own3
  include Other
end
p Own3.new.go
p Sib.new.go
