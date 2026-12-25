# a reopened Errno class reopens the builtin exception
class Errno::ENOENT
  def hb = [:b, message]
end
e = Errno::ENOENT.new
p e.message, e.errno, e.class
p Errno::ENOENT.new("g").message, Errno::ENOENT.new("h").hb
begin; File.open("/nonex/x"); rescue Errno::ENOENT => r; p r.hb, r.errno; end
begin; raise Errno::ENOENT, "r"; rescue SystemCallError => r; p r.hb, r.class; end
class F < Errno::ENOENT; def go = self.hb; end
p F.new("f").go, F.new.message, F.new("f").errno
begin; raise F, "z"; rescue Errno::ENOENT => r; p r.class, r.message; end
p SystemCallError.new(2).hb, SystemCallError.new(2).class
class ::Errno::EACCES
  def message = "mine"
end
p Errno::EACCES.new.message
begin; raise Errno::EACCES; rescue => x; p x.message; end
class Errno::ENOENT; def hc = hb.size; end
p Errno::ENOENT.new.hc, Errno::ENOENT.superclass, Errno::ENOENT.name
p Errno::ENOENT === Errno::ENOENT.new, Errno::ENOENT.new.is_a?(SystemCallError)
class Errno::ENOENT
  def self.mk = new("mk")
end
class G < Errno::ENOENT; end
p Errno::ENOENT.mk.class, G.mk.class, G.mk.message
# the calls on the class itself
class Errno::ENOENT
  def self.al = allocate.class
  def self.sn = send(:new, "s").message
  def self.pn = public_send(:new).message
end
p Errno::ENOENT.allocate.class, Errno::ENOENT.send(:allocate).class, Errno::ENOENT.al, Errno::ENOENT.sn, Errno::ENOENT.pn
p Errno::ENOENT.send(:new, "t").message, Errno::ENOENT.ancestors.take(3), Errno::ENOENT.superclass
begin; Errno::ENOENT.nope; rescue NoMethodError => e; puts e.message; end
