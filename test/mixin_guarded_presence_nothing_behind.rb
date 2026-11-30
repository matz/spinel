# An include or prepend that may not run, of a module whose method nothing
# on the class's chain answers behind it: the readers answer from the cell
# the mixin sets, as its calls do.
module MA; def source = 1; end
class KA; end
if ARGV.size > 3
  class KA; include MA; end
end
p KA.new.respond_to?(:source), KA.method_defined?(:source), KA.public_method_defined?(:source)
p KA.instance_methods.include?(:source), KA.new.methods.include?(:source), defined?(KA.new.source)
p((KA.new.source rescue $!.class))

module MB; def source = 2; end
class KB; end
class SB < KB; end
if ARGV.size > 3
  class KB; include MB; end
end
x = [KB.new, 1].first
y = ARGV.empty? ? SB.new : nil
p x.respond_to?(:source), y.respond_to?(:source), SB.method_defined?(:source)
p [KB.new.respond_to?(:source), KB.method_defined?(:source)], (x.source rescue $!.class)
if ARGV.empty?
  class KB; include MB; end
end
p KB.new.respond_to?(:source), SB.method_defined?(:source), x.source

module MC; def source = 3; end
class KC; def has? = respond_to?(:source); end
if ARGV.size > 3
  class KC; prepend MC; end
end
p KC.new.has?, KC.method_defined?(:source), (KC.new.source rescue $!.class)

module ND; def source = 4; end
module MD; include ND; end
class KD; end
p KD.new.respond_to?(:source)
class KD; include MD; end
p KD.new.respond_to?(:source), KD.method_defined?(:source), KD.new.source

module ME; private def source = 5; end
class KE; end
[].each { class KE; include ME; end }
p KE.new.respond_to?(:source), KE.new.respond_to?(:source, true), KE.private_method_defined?(:source)
[1].each { class KE; include ME; end }
p KE.new.respond_to?(:source, true), KE.private_method_defined?(:source)

module MF; def source = 6; end
class KF; end
begin
  z = [raise("x"), (class KF; include MF; end; 0)]
rescue
end
p((KF.new.method(:source) rescue $!.class), KF.new.respond_to?(:source))

module MG; def source = 7; end
class KG; end
class SG < KG; end
begin
  z = [(class KG; include MG; raise "x"; end; 0)]
rescue
end
p KG.new.respond_to?(:source), [KG.new, SG.new].map { |o| o.respond_to?(:source) }

module MH; def source = 8; end
class KH; end
def kh_has?(o) = o.respond_to?(:source)
begin
  class KH; raise "y" if KH; prepend MH; end
rescue
end
p kh_has?(KH.new), KH.new.respond_to?(:source, true)
