# spinel: not-cruby -- CRuby runs the hooks below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A module's own feature hook (`def self.append_features(base)`) that the mixin cannot expand, and whose body
# does more than its supers: NotImplementedError where the mixin runs, not a mixin with the hook left unrun.

# super under a rescue, after a write of the parameter
$log = []
module ResSuper
  def self.append_features(base)
    base = nil if $c
    begin
      super
    rescue TypeError => e
      $log << e.message
    end
    $log << "done"
  end
  def hi = "ResSuper"
end
$c = true
begin
  class A1; include ResSuper; end
rescue NotImplementedError => e
  puts e.message
end
p $log

# the value of a begin with an ensure written to a local
module EnsSuper
  def self.append_features(base)
    x = begin
      super
    ensure
      $log << "ens"
    end
    $log << x.class.to_s
  end
end
begin
  class A2; include EnsSuper; end
rescue NotImplementedError => e
  puts e.message
end

# a hook that mixes another module in through send
module Inner
  def self.append_features(base)
    $log << "inner #{base}"
    super
  end
  def inner = :inner
end
module Outer
  def self.append_features(base)
    base.send(:include, Inner)
  end
end
begin
  class A3; include Outer; end
rescue NotImplementedError => e
  puts e.message
end

# an extend beside a super under a rescue
module CM; def cm = :cm; end
module ExtRes
  def self.append_features(base)
    base.extend CM
    begin
      super
    rescue TypeError
    end
  end
end
begin
  class A4; include ExtRes; end
rescue NotImplementedError => e
  puts e.message
end

# prepend_features, in class << self
module PrepRes
  class << self
    def prepend_features(base)
      begin
        super
      rescue TypeError
      end
      $log << "prep"
    end
  end
end
begin
  class A5; prepend PrepRes; end
rescue NotImplementedError => e
  puts e.message
end

# a mixin that does not run raises nothing
if ARGV.size > 5
  class A6; include ResSuper; end
end

# a hook in the module's body, which the module's `extend self` makes its own
module ExtSelf
  extend self
  def append_features(base)
    $log << "extself #{base}"
    super
  end
end
begin
  class A8; include ExtSelf; end
rescue NotImplementedError => e
  puts e.message
end

# a hook of only its supers is run as the mixin, quietly (also with a rescue modifier, a return, a value after it)
module Quiet1
  def self.append_features(base) = (super rescue nil)
  def q1 = :q1
end
module Quiet2
  def self.append_features(base)
    begin
      return super
    rescue TypeError
      false
    end
  end
  def q2 = :q2
end
module Quiet3
  def self.append_features(base)
    begin
      super
    rescue TypeError
    end
    base
  end
  def q3 = :q3
end
module Quiet4
  def self.append_features(base)
    begin
      super
    rescue TypeError
    end
    yield base if block_given?
    binding
  end
  def q4 = :q4
end
module Quiet5
  def self.append_features(base)
    begin
      super
    rescue TypeError
    end
    1.5
  end
  def q5 = :q5
end
class A9; include Quiet1; include Quiet2; include Quiet3; include Quiet4; include Quiet5; end
p [A9.new.q1, A9.new.q2, A9.new.q3, A9.new.q4, A9.new.q5]

# a hook of only its super is run as the mixin, quietly
module OnlySuper
  def self.append_features(base)
    begin
      super
    rescue TypeError
    end
  end
  def only = :only
end
class A7; include OnlySuper; end
p A7.new.only

# a super with a call as its argument runs that call, which the hook left unrun drops
def note(b) = ($log << :note; b)
module ArgSuper
  def self.append_features(base)
    super(note(base))
  end
  def arg = :arg
end
begin
  class A10; include ArgSuper; end
rescue NotImplementedError => e
  puts e.message
end

# a super that passes the hook's own arguments on, or a block, is the mixin itself
module Fwd1
  def self.append_features(*a)
    super(*a)
  end
  def fw1 = :fw1
end
module Fwd2
  def self.append_features(base, **kw)
    super(base, **kw)
  end
  def fw2 = :fw2
end
module Fwd3
  def self.append_features(base)
    super { :x }
  end
  def fw3 = :fw3
end
module Fwd4
  def self.append_features(*a)
    begin
      super(*a)
    rescue TypeError
    end
  end
  def fw4 = :fw4
end
module Fwd5
  def self.append_features(base)
    begin
      return super
    rescue TypeError
    end
    nil
  end
  def fw5 = :fw5
end
class A11; include Fwd1; include Fwd2; include Fwd3; include Fwd4; include Fwd5; end
p [A11.new.fw1, A11.new.fw2, A11.new.fw3, A11.new.fw4, A11.new.fw5]
module Fwd6
  def self.append_features(base)
    super(base)
  end
  def fw6 = :fw6
end
module Fwd7
  def self.append_features(...)
    super(...)
  end
  def fw7 = :fw7
end
K11 = Class.new { include Fwd1; include Fwd6 }
p [K11.new.fw1, K11.new.fw6]
class A15; include Fwd7; end
p A15.new.fw7

# a super that may not run, or mixes the module into another receiver
module Skip1
  def self.append_features(base)
    super if block_given?
  end
end
module Skip2
  def self.append_features(base, opt = nil)
    return
    super
  end
end
module Other1
  def self.append_features(base, other = Object)
    super(other)
  end
end
begin
  class A12; include Skip1; end
rescue NotImplementedError => e
  puts e.message
end
begin
  class A13; include Skip2; end
rescue NotImplementedError => e
  puts e.message
end
begin
  class A14; include Other1; end
rescue NotImplementedError => e
  puts e.message
end
p $log
# Quiet too: a lone optional parameter, a block literal the super ignores, `&nil`, and a rescued super in a builder
module Qo1
  def self.append_features(base = nil)
    super(base)
  end
  def q1 = :q1
end
module Qo2
  def self.append_features(base)
    super { base = nil }
  end
  def q2 = :q2
end
module Qo3
  def self.append_features(base)
    super(base, &nil)
  end
  def q3 = :q3
end
module Qo4
  def self.append_features(base)
    super rescue nil
  end
  def q4 = :q4
end
module Qo5
  def self.append_features(base = nil, *rest)
    super(base)
  end
  def q5 = :q5
end
class A16; include Qo1; include Qo2; include Qo3; include Qo5; end
K12 = Class.new { include Qo4 }
p [A16.new.q1, A16.new.q2, A16.new.q3, K12.new.q4, A16.new.q5]
# Still raise: the optional parameter written, a write after the super's block
module Ro1
  def self.append_features(base = nil)
    base = Object
    super(base)
  end
end
module Ro2
  def self.append_features(base)
    super { }
    base = nil
  end
end
begin
  class A17; include Ro1; end
rescue NotImplementedError => e
  puts e.message
end
begin
  class A18; include Ro2; end
rescue NotImplementedError => e
  puts e.message
end
