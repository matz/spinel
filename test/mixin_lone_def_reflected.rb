# A module's def behind a condition in its body that does not hold, beside
# a later module's lone def: the reflection readers of the name read the cells
# a call reads, so a call before the lone def raises, the readers say the
# method is not there, and a Method's maker raises NameError, as in CRuby.
module Left; end
module Right; end
class Host
  include Right
  include Left
  def ask = (chosen rescue $!.class)
  def self_ask = [respond_to?(:chosen), defined?(chosen), (respond_to?(:chosen, true) ? 1 : 0)]
end
def readers(n)
  h = Host.new
  [h.respond_to?(:chosen), h.respond_to?(n), Host.method_defined?(:chosen), Host.public_method_defined?(:chosen),
   Host.private_method_defined?(:chosen), Host.instance_methods.count(:chosen), Host.instance_methods(false).sort,
   h.methods.include?(:chosen), h.public_methods.include?(:chosen), Host.public_instance_methods.include?(:chosen),
   defined?(h.chosen), h.self_ask]
end
module Left; z = ARGV.size > 3 && (def chosen = 1); end
p Host.new.ask
p((Host.new.chosen rescue $!.class))
p readers([:chosen].first)
p((Host.new.method(:chosen) rescue $!.class))
p((Host.instance_method(:chosen) rescue $!.class))
p(Host.new.respond_to?(:chosen) ? Host.new.chosen : :none)
module Right; def chosen = 2; end
p Host.new.ask, Host.new.chosen
p readers([:chosen].first)
p Host.new.method(:chosen).owner, Host.instance_method(:chosen).owner, Host.new.method(:chosen).call

# A subclass and a boxed receiver read the same cells.
module LeftB; end
module RightB; end
class HostB
  include RightB
  include LeftB
  def ask = (picked rescue $!.class)
end
class SubB < HostB; end
module LeftB; z = ARGV.size > 3 && (def picked = 1); end
x = [SubB.new, 1].first
p SubB.new.ask, SubB.new.respond_to?(:picked), SubB.method_defined?(:picked), SubB.instance_methods.include?(:picked), x.respond_to?(:picked)
module RightB; def picked = 2; end
p SubB.new.ask, SubB.new.respond_to?(:picked), SubB.method_defined?(:picked), SubB.instance_methods.include?(:picked), x.respond_to?(:picked)

# Where the condition holds, the module's def answers from the start.
module LeftC; end
module RightC; end
class HostC
  include RightC
  include LeftC
  def ask = (named rescue $!.class)
end
module LeftC; z = ARGV.size < 3 && (def named = 1); end
p HostC.new.ask, HostC.new.respond_to?(:named), HostC.method_defined?(:named), HostC.new.method(:named).call
module RightC; def named = 2; end
p HostC.new.ask, HostC.new.respond_to?(:named), HostC.instance_methods.count(:named)
