# A `class << self` attr_reader / attr_accessor on a Class value held in a
# poly (boxed) slot dispatches in poly_cls_value_prearm beside instance
# methods, class methods of other classes, and builtin methods of the same name.

class Command
  class << self
    attr_reader :description

    def inherited(subclass)
      super
      subclass.instance_variable_set(:@description, description)
    end

    def desc(text)
      @description = text
    end
  end
end

class Encode < Command
  desc "Encode timestamps"
end

class Decode < Command
  desc "Decode timestamps"
end

class Plain < Command
end

module Banner
  def self.description(cmd)
    cmd.respond_to?(:description) ? cmd.description : nil
  end
end

class PrivateUsage
  private

  def description(cmd)
    cmd.to_s
  end
end

class PublicUsage
  def description
    "usage-inst"
  end
end

class IntUsage
  def description
    42
  end
end

def read_desc(x)
  x.respond_to?(:description) ? x.description : nil
end

[Encode, Decode, Plain, Command, PrivateUsage.new, PublicUsage.new, IntUsage.new, "str"].each do |v|
  tag = v.is_a?(Class) ? v.to_s : v.class.to_s
  puts "desc #{tag}: #{read_desc(v).inspect}"
end

[Encode, Plain].each do |k|
  puts "banner #{k}: #{Banner.description(k).inspect}"
end

# Singleton attr_accessor overriding an inherited class method beside an
# instance method of the same name, for both reader and writer.
class Base
  def self.label = "base"
  def self.label=(v)
    @log = v
  end
  def self.log = @log
end

class Child < Base
  class << self
    attr_accessor :label
    alias_method :lbl, :label
    alias_method :lbl=, :label=
  end
end

class Grand < Child
end

class InstLabel
  def initialize(v)
    @v = v
  end
  def label
    @v
  end
  def label=(v)
    @v = v
  end
end

def get_label(x); x.label; end
def set_label(x, v); x.label = v; end

inst = InstLabel.new("i0")
[Base, Child, Grand, inst].each { |x| p get_label(x) }
p set_label(Child, "c1")
p set_label(Grand, "g1")
p set_label(Base, "b1")
p set_label(inst, "i1")
[Base, Child, Grand, inst].each { |x| p get_label(x) }
p Base.log

# Singleton attr_reader colliding with builtin methods on a poly receiver.
class BuiltinCol
  class << self
    attr_reader :size, :source, :day

    def setup(sz, src, d)
      @size = sz
      @source = src
      @day = d
    end
  end
end

class SubB < BuiltinCol
  setup "big", "cmd-src", "monday"
end

class EmptyB < BuiltinCol
end

class OtherB
end

def get_size(x); x.size; end
def get_source(x); x.source; end
def get_day(x); x.day; end

p [get_size(SubB), get_size(EmptyB), get_size([1, 2, 3])]
p [get_source(SubB), get_source(EmptyB), get_source(/abc/)]
p [get_day(SubB), get_day(EmptyB), get_day(Time.utc(2025, 1, 6))]

begin
  get_size(OtherB)
rescue NoMethodError => e
  puts "nomethod: #{e.class}"
end

# 1. Block-pass expression runs once before singleton accessor dispatch.
bp_ticks = 0
bp_make = -> { bp_ticks += 1; proc {} }
def get_label_bp(x, &b); x.label(&b); end
p [get_label_bp(Child, &bp_make.call), get_label_bp(inst, &bp_make.call), bp_ticks]
bp_side = 0
x_bp = ARGV.size == 999 ? inst : Child
p [x_bp.label(&(bp_side += 1; nil)), bp_side]

# 2. Private singleton accessor raises NoMethodError on ordinary call, works via send.
class SecretLabel
  class << self
    attr_reader :label
    private :label
  end
  @label = "hidden"
end
begin
  get_label(SecretLabel)
rescue NoMethodError => e
  p [:secret_err, e.class]
end
def send_label(x); x.send(:label); end
p [:secret_send, send_label(SecretLabel), send_label(Child)]

# 3. Frozen class raises FrozenError on direct and poly singleton accessor writes.
class FrozenLabel
  class << self
    attr_accessor :label
  end
  @label = "orig"
end
FrozenLabel.freeze
begin
  FrozenLabel.label = "direct"
rescue FrozenError => e
  p [:frozen_direct, e.class, FrozenLabel.label]
end
begin
  set_label(FrozenLabel, "poly")
rescue FrozenError => e
  p [:frozen_poly, e.class, FrozenLabel.label]
end

# 4. Float write through poly Class receiver widens Integer class-ivar slot.
class PolyFloatCiv
  class << self
    attr_accessor :num_val
  end
  @num_val = 1
end
class InstNumVal
  attr_accessor :num_val
  def initialize(v) = @num_val = v
end
def set_num_val(x, v); x.num_val = v; end
in_nv = InstNumVal.new(10)
[PolyFloatCiv, in_nv].each { |x| set_num_val(x, 1.5) }
p [:float_civ, PolyFloatCiv.num_val, in_nv.num_val]

# 5. Block call on builtin Class value ignores block for Module#name.
class NameCol
  class << self
    attr_reader :name
  end
  @name = "custom_name"
end
class InstName
  def name = "inst_name"
end
p([NameCol, String, InstName.new].map { |x| x.name { 1 } })

# 6. Nil Process::Status#stopsig stays nil beside a singleton attr_reader :stopsig.
class StopCol
  class << self
    attr_reader :stopsig
  end
  @stopsig = :stopped
end
def get_stopsig(x); x.stopsig; end
system("true")
p [get_stopsig(StopCol), get_stopsig($?)]
