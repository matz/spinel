# Regression test for instance_eval / instance_exec on Modules and Classes
# (direct literal blocks, forwarded &block, bare self-calls inside class
# methods / class bodies / extend self / module_function, inherited class
# methods, dynamic TY_CLASS receivers, stored procs, and custom overrides).

# 1. Literal block on module
module Config1
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
end
Config1.instance_eval do
  time_zone "Asia/Tokyo"
end
puts "1: #{Config1.values[:time_zone].inspect}"

# 2. bare instance_eval(&block) inside def self.configure
module Config2
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def self.configure(&block)
    instance_eval(&block)
  end
end
Config2.configure do
  time_zone "Asia/Tokyo"
end
puts "2: #{Config2.values[:time_zone].inspect}"

# 3. self.instance_exec(&block) with args + caller local shadowing
module Config3
  @values = {}
  def self.values = @values
  def self.time_zone(name, prefix)
    @values[:time_zone] = "#{prefix}:#{name}"
  end
  def self.configure(prefix, &block)
    tz = "ignored"
    self.instance_exec(prefix, &block)
  end
end
tz = "Asia/Tokyo"
Config3.configure("JP") do |p|
  time_zone tz, p
end
puts "3: #{Config3.values[:time_zone].inspect}"

# 4. Explicit Config4.instance_eval(&block) and class << self bare instance_eval
module Config4
  @values = {}
  class << self
    def values = @values
    def time_zone(name)
      @values[:time_zone] = name
    end
    def configure(&block)
      Config4.instance_eval(&block)
    end
    def configure_bare(&block)
      instance_eval(&block)
    end
  end
end
Config4.configure do
  time_zone "Asia/Tokyo"
end
puts "4a: #{Config4.values[:time_zone].inspect}"
Config4.configure_bare do
  time_zone "America/New_York"
end
puts "4b: #{Config4.values[:time_zone].inspect}"

# 5. extend self + bare instance_eval(&block)
module Config5
  extend self
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def configure(&block)
    instance_eval(&block)
  end
end
Config5.configure do
  time_zone "Asia/Tokyo"
end
puts "5: #{Config5.values[:time_zone].inspect}"

# 6. module_function + bare instance_eval(&block)
module Config6
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def configure(&block)
    instance_eval(&block)
  end
  module_function :configure
end
Config6.configure do
  time_zone "Asia/Tokyo"
end
puts "6: #{Config6.values[:time_zone].inspect}"

# 7. Class + subclass inheritance + multi-hop forwarding + singleton accessor
#    + private inherited class method writing class-level @ivar + Kernel override
class BaseCfg
  class << self
    attr_accessor :label
    private
    def secret(v)
      @secret = v
    end
  end
  def self.secret_val = @secret
  def self.configure(&block)
    instance_eval(&block)
  end
  def self.outer(&block)
    configure(&block)
  end
end
class SubCfg < BaseCfg
  def self.format(s)
    "sub:#{s}"
  end
  def self.tag(v)
    @tag = format(v)
  end
  def self.tag_val = @tag
end
SubCfg.outer do
  tag "ok"
  secret "s1"
  self.label = "lbl"
end
puts "7a: #{SubCfg.tag_val} #{SubCfg.secret_val} #{SubCfg.label} base=#{BaseCfg.secret_val.inspect}"
SubCfg.instance_eval do
  secret "s2"
end
puts "7b: #{SubCfg.secret_val} base=#{BaseCfg.secret_val.inspect}"

# 8. Dynamic TY_CLASS receiver + direct instance_exec
k = [Config1, Config2][0]
k.instance_eval do
  time_zone "UTC"
end
puts "8a: #{Config1.values[:time_zone].inspect}"
Config1.instance_exec("EU", "Berlin") do |region, city|
  time_zone "#{region}/#{city}"
end
puts "8b: #{Config1.values[:time_zone].inspect}"

# 9. Stored procs passed with &pr (including built-in-colliding class method `values`)
pr = proc { time_zone "Europe/London" }
Config1.instance_eval(&pr)
pr_val = proc { values[:time_zone] }
puts "9a: #{Config1.instance_eval(&pr_val).inspect}"
h_or_c = [Config1, { a: 42 }]
puts "9b: #{h_or_c[0].values[:time_zone]} / #{h_or_c[1].values.inspect}"

# 10. Return values + nested instance_eval + class body bare instance_eval
r = Config1.instance_eval { values[:time_zone] }
r2 = Config2.configure { values[:time_zone] }
nested = Config1.instance_eval do
  a = values[:time_zone]
  b = Config2.instance_eval { values[:time_zone] }
  "#{a}+#{b}"
end
puts "10: #{r} / #{r2} / #{nested}"

class BodyCfg
  def self.set_v(x)
    @v = x
  end
  def self.v = @v
  instance_eval do
    set_v "from-body"
  end
end
puts "11: #{BodyCfg.v}"

# 12. User class defining its own `def self.instance_eval` is not hijacked
class CustomIE
  def self.instance_eval(&b)
    "custom:#{b.call}"
  end
  def self.forward_explicit(&b)
    self.instance_eval(&b)
  end
  def self.marker = :class_side
end
class CallerCtx
  def marker = :caller_side
  def run_forward = CustomIE.forward_explicit { marker }
end
puts "12: #{CustomIE.instance_eval { "hi" }}"
puts "12b: #{CallerCtx.new.run_forward}"

# 13. Divergent block return types across call sites of a forwarding class method
puts "13: #{Config2.configure { :sym }.inspect} / #{Config2.configure { 42 }.inspect} / #{Config2.configure { "str" }.inspect}"

# 14. Dynamic class dispatch: wrong-arity class method + public Object fallback with different return types
class Object
  def ie_arity_fb = "from-object"
end
class ArityOnly
  def self.ie_arity_fb(a, b) = a + b
end
class NoArityMethod; end
def call_arity_fb(k) = k.ie_arity_fb
puts "14a: #{call_arity_fb(NoArityMethod)}"
begin
  call_arity_fb(ArityOnly)
rescue ArgumentError
  puts "14b: ArgumentError"
end

# 15. User-defined self.members on a class or Struct subclass inside instance_eval
class CustomMembers
  def self.members = :custom_class
end
CustomStructMembers = Struct.new(:x)
class SubStructMembers < CustomStructMembers
  def self.members = :custom_struct
end
puts "15a: #{CustomMembers.instance_eval { members }.inspect}"
puts "15b: #{SubStructMembers.instance_eval { members }.inspect}"
puts "15c: #{CustomStructMembers.instance_eval { members }.inspect}"
puts "15d: #{CustomStructMembers.instance_eval { self.members }.inspect}"
members_proc = proc { members }
puts "15e: #{CustomMembers.instance_eval(&members_proc).inspect} / #{SubStructMembers.instance_eval(&members_proc).inspect} / #{CustomStructMembers.instance_eval(&members_proc).inspect}"

# 16. Bare instance_eval(&FACTORY) in a subclass body with an inherited factory proc
class FactoryBase
  FACTORY = proc { build }
  def self.build = new
end
class FactorySub < FactoryBase
  RESULT = instance_eval(&FACTORY)
end
puts "16: #{FactorySub::RESULT.class}"
