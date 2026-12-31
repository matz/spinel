# Boxed Data#with with no arguments returns self (for both plain Data and Data
# with a custom initialize), while non-Data receivers still raise NoMethodError.
S = Struct.new(:a, :b)
D = Data.define(:a, :b)
Custom = Data.define(:a, :b) do
  def initialize(a:, b: 10)
    super(a: a, b: b)
  end
end

def box(kind)
  case kind
  when :plain then D.new(1, 2)
  when :custom then Custom.new(a: 3)
  else S.new(4, 5)
  end
end

d = box(:plain)
p d.with.deconstruct
p d.with.equal?(d)
p d.with(a: 9).deconstruct

c = box(:custom)
p c.with.deconstruct
p c.with.equal?(c)
p c.with(b: 20).deconstruct

begin
  box(:struct).with
  p :unexpected
rescue NoMethodError => e
  p [:struct, e.class]
end
