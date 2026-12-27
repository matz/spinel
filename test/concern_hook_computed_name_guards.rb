# spinel: not-cruby -- verifies Spinel's runtime NotImplementedError guard on computed names beside Concern hooks (CRuby executes these calls)

module Concern
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end

  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

module SimpleConcern
  def append_features(base)
    super
    base.class_eval(&@_simple_block) if instance_variable_defined?(:@_simple_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_simple_block = block
    else
      super
    end
  end
end

$single_slot = rand > 2 ? "@other" : :@_single_block
module SingleHookConcern
  def append_features(base)
    super
    target = rand > 2 ? Object.new : self
    target.instance_variable_set($single_slot, nil)
    base.class_eval(&@_single_block) if instance_variable_defined?(:@_single_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_single_block = block
    else
      super
    end
  end
end

$multi_slot = rand > 2 ? "@other" : :@_multi_block
module MultiHookConcern
  def append_features(base)
    return false if base < self
    super
    target = rand > 2 ? Object.new : self
    target.instance_variable_set($multi_slot, nil)
    base.class_eval(&@_multi_block) if instance_variable_defined?(:@_multi_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_multi_block = block
    else
      super
    end
  end
end

class Dummy
  def ping(x = 0) = x + 1
  def extended(_) = :dummy
  def included(&b) = b ? b.call : :dummy
  def name = "Dummy"
end

class Proxy
  def initialize(target) = @target = target
  def self.forward(target, ...)
    target.__send__(...)
  end
  def self.forward_to(target, name, ...)
    target.__send__(name, ...)
  end
  def send_ary(args)
    @target.__send__(*args)
  end
end

class SneakyIncluded
  def to_s = "harmless"
  def to_str = "included"
end

class PrivSneakyIncluded
  def to_s = "harmless"
  private def to_str = "included"
end

class SneakyIvar
  def to_s = "@harmless"
  def to_str = "@_dependencies"
end

class HarmlessToStr
  def to_s = "included"
  def to_str = "name"
end

class CounterName
  attr_reader :calls
  def initialize(str)
    @str = str
    @calls = 0
  end
  def to_str
    @calls += 1
    @str
  end
end

class FlipToStr
  attr_reader :calls
  def initialize(first, second)
    @first = first
    @second = second
    @calls = 0
  end
  def to_s = "harmless"
  def to_str
    @calls += 1
    @calls == 1 ? @first : @second
  end
end

class BadToStr
  def to_str = 123
end

class NilToStr
  def to_str = nil
end

def set_on(object, name, value) = object.instance_variable_set(name, value)
def call_on(object, name, *args) = object.send(name, *args)
def method_on(object, name) = object.method(name)
def call_poly(o, m, *a, &b) = o.public_send(m, *a, &b)
def call_inclu(o, suf, &b) = o.public_send("inclu#{suf}", &b)
def helper_a(o, m, *a) = o.public_send(m, *a)
def helper_b(o, m, *a) = o.public_send(m, *a)
def sneak(o, m, a) = o.send((o = Dummy.new; m), a)

def expect_guard(label)
  begin
    yield
  rescue NotImplementedError
    puts "#{label}: raised"
    return
  end
  raise "guard missed: #{label}"
end

def expect_type_error(label)
  begin
    yield
  rescue TypeError
    puts "#{label}: TypeError"
    return
  end
  raise "TypeError missed: #{label}"
end

module Tagged
  extend Concern
  included { def tag = "tag of #{self.class}" }
end

module Named
  extend Concern
  include Tagged
  included { def label = "named #{tag}" }
end

class Person
  include Named
end

module SimpleMod
  extend SimpleConcern
  included { def hi = :first }
end

class SimpleHost
  include SimpleMod
end

module M1
  extend Concern
  included { def m1 = 1 }
end

class C1
  include M1
end

module M2
  extend Concern
  included { def m2 = 2 }
end

class C2
  include M2
end

module SingleMod
  extend SingleHookConcern
  included { def only = :single }
end

module MultiMod1
  extend MultiHookConcern
  included { def multi = :one }
end

module MultiMod2
  extend MultiHookConcern
  included { def multi = :two }
end

p Person.new.label, SimpleHost.new.hi, C1.new.m1 + C2.new.m2
p set_on(Dummy.new, :@x, 1), call_on(Dummy.new, :ping, 2), method_on(Dummy.new, :name).call
p call_poly(Dummy.new, :ping, 4), call_inclu(Dummy.new, "ded") { :ok }
p helper_a(Dummy.new, :ping, 10), helper_b(Dummy.new, :ping, 20), sneak(Dummy.new, :extended, 1)
p Proxy.forward(Dummy.new, :ping, 5), Proxy.forward_to(Dummy.new, :ping, 6)

# Guards from concern_hook_beside_computed_names.rb
expect_guard("ivar_set @_dependencies") { set_on(Tagged, "@_dependencies", []) }
expect_guard("send extended") { call_on(Concern, :extended, Module.new) }
expect_guard("method extended") { method_on(Concern, :extended) }
expect_guard("forward extended") { Proxy.forward(Concern, :extended, Module.new) }
expect_guard("forward_to extended") { Proxy.forward_to(Concern, :extended, Module.new) }

# All 6 guards from concern_hook_computed_send_checks.rb
expect_guard("simple concern included") { call_inclu(SimpleMod, "ded") { def hi = :second } }
expect_guard("simple concern ivar_set") { call_poly(SimpleMod, :"instance_variable_#{'set'}", :@_simple_block, proc { def hi = :third }) }
expect_guard("barred-for-extended included") { call_inclu(M1, "ded") { def m1 = 9 } }
expect_guard("helper_a extended") { helper_a(Concern, :"exten#{'ded'}", Module.new) }
expect_guard("helper_b extended") { helper_b(Concern, :"exten#{'ded'}", Module.new) }
expect_guard("sneak extended") { sneak(Concern, :"exten#{'ded'}", Module.new) }

# Cloned hook copy: first-and-only expansion and repeated expansions
begin
  class SingleHost
    include SingleMod
  end
  raise "guard missed: cloned hook single expansion"
rescue NotImplementedError
  puts "cloned hook single expansion: raised"
end

begin
  class MultiHost1
    include MultiMod1
  end
  raise "guard missed: cloned hook first expansion"
rescue NotImplementedError
  puts "cloned hook first expansion: raised"
end

begin
  class MultiHost2
    include MultiMod2
  end
  raise "guard missed: cloned hook second expansion"
rescue NotImplementedError
  puts "cloned hook second expansion: raised"
end

# Name objects using to_str (not to_s) and non-convertible names raising TypeError
expect_guard("to_str send included") { call_poly(SimpleMod, SneakyIncluded.new) { def hi = :x } }
expect_guard("private to_str send included") { call_poly(SimpleMod, PrivSneakyIncluded.new) { def hi = :x } }
expect_guard("to_str ivar_set @_dependencies") { set_on(Tagged, SneakyIvar.new, []) }
expect_guard("to_str forward included") { Proxy.forward(SimpleMod, SneakyIncluded.new) { def hi = :x } }

p [:harmless_to_str, call_poly(SimpleMod, HarmlessToStr.new)]

# Single to_str evaluation and FlipToStr TOCTOU protection (non-splat and splat/forwarding)
cn1 = CounterName.new("name")
p [:counter_send, call_poly(SimpleMod, cn1), cn1.calls]
cn2 = CounterName.new("@safe_c")
p [:counter_ivar, set_on(Tagged, cn2, 9), Tagged.instance_variable_get(:@safe_c), cn2.calls]
cn3 = CounterName.new("name")
p [:counter_method, method_on(SimpleMod, cn3).call, cn3.calls]
cn4 = CounterName.new("name")
p [:counter_fwd, Proxy.forward(SimpleMod, cn4), cn4.calls]
cn5 = CounterName.new("name")
cn5_args = [cn5]
p [:counter_splat, Proxy.new(SimpleMod).send_ary(cn5_args), cn5.calls, cn5_args[0].equal?(cn5)]
cn6 = CounterName.new("name")
p [:counter_frozen_splat, Proxy.new(SimpleMod).send_ary([cn6].freeze), cn6.calls]

fl1 = FlipToStr.new("name", "included")
p [:flip_send, call_poly(SimpleMod, fl1) { def hi = :hacked }, fl1.calls]
fl2 = FlipToStr.new("@ok_flip", "@_dependencies")
p [:flip_ivar, set_on(Tagged, fl2, []), fl2.calls]
fl3 = FlipToStr.new("name", "included")
p [:flip_fwd, Proxy.forward(SimpleMod, fl3) { def hi = :hacked }, fl3.calls]
fl4 = FlipToStr.new("name", "included")
fl4_args = [fl4]
p [:flip_splat, Proxy.new(SimpleMod).send_ary(fl4_args), fl4.calls, fl4_args[0].equal?(fl4)]
expect_guard("flip first=included send") { call_poly(SimpleMod, FlipToStr.new("included", "name")) { def hi = :x } }
expect_guard("flip first=included splat") { Proxy.new(SimpleMod).send_ary([FlipToStr.new("included", "name")]) }

expect_type_error("send integer") { call_poly(SimpleMod, 123) }
expect_type_error("send object") { call_poly(SimpleMod, Object.new) }
expect_type_error("ivar_set integer") { set_on(Tagged, 123, []) }
expect_type_error("ivar_set object") { set_on(Tagged, Object.new, []) }
expect_type_error("send bad to_str") { call_poly(SimpleMod, BadToStr.new) }
expect_type_error("send nil to_str") { call_poly(SimpleMod, NilToStr.new) }

# A splatted list is read once, a to_str that gives nil is asked once, and
# the name is converted after the other arguments are evaluated
class ProbeArgs
  def initialize = @n = 0
  attr_reader :n
  def to_a
    @n += 1
    [@n == 1 ? :name : :to_s]
  end
end
def send_splat(o, a) = o.__send__(*a)
pa = ProbeArgs.new
p [:splat_once, send_splat(SimpleMod, pa), pa.n]
fl = FlipToStr.new(nil, "name")
begin
  p call_poly(SimpleMod, fl)
rescue TypeError => e
  p [:type_error, e.message[-27..]]
end
p fl.calls
class MutName
  attr_accessor :text
  def initialize = @text = "@zz_before"
  def to_str = @text
end
mn = MutName.new
set_on(Tagged, mn, 1)
def retext(n) = n.respond_to?(:text=) ? (n.text = "@zz_after"; 7) : 7
def set_late(o, name) = o.instance_variable_set(name, retext(name))
set_late(Tagged, "@zz_plain")
class Plain; end
set_late(Plain.new, "@zz_p")
set_late(Dummy.new, "@zz_d")
set_late(Tagged, mn)
p Tagged.instance_variable_get(:@zz_before), Tagged.instance_variable_get(:@zz_after)

# A String subclass's own == does not pass the check
class DeafName < String
  def ==(other) = false
end
expect_guard("subclass send included") { call_poly(SimpleMod, DeafName.new("included")) { def hi = :x } }
expect_guard("subclass ivar_set @_dependencies") { set_on(Tagged, DeafName.new("@_dependencies"), []) }

# A String subclass's own to_s does not pass the check
class MaskedName < String
  def to_s = "harmless"
end
expect_guard("masked send included") { Proxy.new(SimpleMod).send_ary([MaskedName.new("included")]) }

# A to_str that rewrites the receiver's local does not change the receiver asked
class SwappingName
  def initialize(&swap) = @swap = swap
  def to_str
    @swap.call
    "included"
  end
end
def send_swapped
  target = SimpleMod
  name = SwappingName.new { target = Object.new }
  target.public_send(name)
end
expect_guard("swapped receiver included") { send_swapped }
