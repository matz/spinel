# A subclass's own visibility word settles the method it inherits, whatever a
# word of the parent's does, with a send(:m) in the parent and calls in methods.
def t
  yield
rescue NoMethodError => e
  e.message
end

# methods made ahead of the classes they name
def early = t { Pub.x }

class Base
  def self.own = send(:x)
  def self.x = 7
  private_class_method :x
  def self.run(k) = t { k.x }
end
class Pub < Base; public_class_method :x; end
class Sec < Base; class << self; public :x; end; end
class Prot < Base
  class << self
    protected :x
    def peer(o) = o.x
  end
end
class Sup < Base; class << self; public def x = super + 1; end; end
class Under < Pub; end
class Shut < Under; private_class_method :x; end
class Twice < Base; public_class_method :x; private_class_method :x; end

def direct = [t { Base.x }, t { Pub.x }, t { Sec.x }, t { Prot.x }, t { Sup.x }, t { Under.x }, t { Shut.x }, t { Twice.x }]
def through(o) = t { o.x }
def answers = [Base.respond_to?(:x), Pub.respond_to?(:x), Sec.respond_to?(:x), Prot.respond_to?(:x), Shut.respond_to?(:x), Twice.respond_to?(:x)]
puts direct, early, Base.run(Pub), through(Sec), through(Under)
p answers
puts Prot.peer(Prot), Base.own, Pub.own, Shut.own, Sup.own
puts t { Pub.public_send(:x) }, t { Shut.public_send(:x) }

# the parent's words after the subclass's change the parent alone
class Open
  def self.own = send(:y)
  def self.y = 8
end
class Closed < Open; private_class_method :y; end
class Same < Open; public_class_method :y; end
def three = [t { Open.y }, t { Closed.y }, t { Same.y }]
puts three
class Open; private_class_method :y; end
puts three
class Open; public_class_method :y; end
puts three

# extended
module Ext
  def ext_own = send(:z)
  private def z = 9
end
class E1; extend Ext; public_class_method :z; end
class E2; extend Ext; end
class E3 < E2; class << self; public :z; end; end
def extended = [t { E1.z }, t { E2.z }, t { E3.z }]
puts extended, E3.ext_own

# instance methods
class IBase
  def own = send(:w)
  def w = 10
  private :w
end
class IPub < IBase; public :w; end
class IProt < IBase; protected :w; def peer(o) = o.w; end
class ISup < IBase; public def w = super + 1; end
class IShut < IPub; private :w; end
def inst = [t { IBase.new.w }, t { IPub.new.w }, t { IProt.new.w }, t { ISup.new.w }, t { IShut.new.w }]
def one(o) = [t { o.w }, t { o.public_send(:w) }, o.respond_to?(:w), o.own]
puts inst, IProt.new.peer(IProt.new)
[IBase, IPub, IProt, ISup, IShut].each { |k| p one(k.new) }

module Inc
  def inc_own = send(:v)
  private def v = 11
end
class I1; include Inc; public :v; end
class I2; include Inc; end
class I3 < I2; public :v; end
def included = [t { I1.new.v }, t { I2.new.v }, t { I3.new.v }]
puts included, I3.new.inc_own

# a class no call reaches by the name
class Far
  def self.own = send(:u)
  def self.u = 12
  private_class_method :u
end
class Mid < Far; class << self; protected :u; def peer(o) = o.u; end; end
class Near < Far; private_class_method :u; end
puts Mid.peer(Mid), Near.own

# a public word and a private one after it, on a class a parameter holds, with the parent's word repeated later
class Again
  def self.own = send(:r)
  def self.r = 13
  private_class_method :r
end
class Reshut < Again; public_class_method :r; private_class_method :r; end
class Reopened < Again; public_class_method :r; end
def held(k) = t { k.public_send(:r) }
def plain(k) = t { k.r }
puts held(Reshut), plain(Reshut), held(Reopened), plain(Reopened), Reshut.own
class Again; private_class_method :r; end
puts held(Reshut), plain(Reshut), held(Reopened), plain(Reopened)
