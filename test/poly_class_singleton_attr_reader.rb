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
