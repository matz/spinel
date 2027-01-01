# Regression tests for unified protocol-hook resolution (cplan_protocol_hook):
# - module-defined conversion hooks (to_str, to_ary, to_a, marshal _dump/_load, inspect_ivars)
# - attr_reader fallback on to_str and to_int
# - yielding conversion hooks via proc-form clone (to_str via CPH_PROC_FORM, to_ary)
# - Range#succ, dig, exception message/to_s/inspect hooks
# - operator hooks: guard-class Rational#== in boxed dispatch and Regexp#hash isolation

module ConvMix
  def to_str = "mix_str"
  def to_ary = [10, 20]
  def _dump(_limit) = "dumped"
  def instance_variables_to_inspect = [:@shown]
end

module ToAMix
  def to_a = [30, 40]
end

class MixedBox
  include ConvMix
  def initialize
    @shown = 1
    @hidden = 2
  end
  def self._load(data)
    "loaded:#{data}"
  end
end

class ToAOnly
  include ToAMix
end

class AttrStr
  attr_reader :to_str
  def initialize(s) = @to_str = s
end

class AttrInt
  attr_reader :to_int
  def initialize(n) = @to_int = n
end

class YieldStr
  def to_str
    yield if block_given?
    "yield_str"
  end
end

class YieldAry
  def to_ary
    yield if block_given?
    [7, 8]
  end
end

class Stepper
  attr_reader :n
  def initialize(n) = @n = n
  def succ = Stepper.new(@n + 1)
  def <=>(other) = @n <=> other.n
end

class Diggable
  def dig(k, *rest)
    rest.empty? ? "got:#{k}" : "deep:#{k}:#{rest.length}"
  end
end

class CustomErr < StandardError
  def message = "custom_msg"
  def inspect = "#<CustomErr custom_inspect>"
end

class ToSErr < StandardError
  def to_s = "custom_tos"
end

class Rational
  def ==(other) = other.is_a?(Integer) && other == 999 ? true : super
end

class Regexp
  def hash = 12345
end

class PlainKey; end

mb = MixedBox.new
p [:to_str_mod, "prefix:" + mb]
a, b = mb
p [:to_ary_mod, a, b]
p [:to_a_mod, Array(ToAOnly.new)]
p [:marshal_mod, Marshal.load(Marshal.dump(mb))]
p [:inspect_ivars, mb.inspect.include?("@shown=1"), mb.inspect.include?("@hidden")]

p [:attr_to_str, "val:" + AttrStr.new("ok")]
p [:attr_to_int, [100, 200, 300][AttrInt.new(1)]]
p [:yield_to_str, "p:" + YieldStr.new]
x, y = YieldAry.new
p [:yield_to_ary, x, y]
p [:succ_range, (Stepper.new(1)..Stepper.new(3)).map(&:n)]
p [:dig_nested, { a: Diggable.new }.dig(:a, :k, 1, 2)]

begin
  raise CustomErr
rescue CustomErr => e
  p [:exc_msg_inspect, e.message, e.inspect]
end

begin
  raise ToSErr
rescue ToSErr => e
  p [:exc_tos, e.message]
end

vals = [Rational(1, 2), 42]
p [:boxed_rat_eq, vals[0] == 999, vals[0] == 1, vals[1] == 42]
h = { /abc/ => :re, PlainKey.new => :pk }
p [:guard_hash, /abc/.hash, h.size]
