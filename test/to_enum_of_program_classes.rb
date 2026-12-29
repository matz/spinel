# to_enum and enum_for the program's own classes define, beside Kernel's: each value runs its class's,
# and one whose class has none makes the Enumerator.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Foo; def to_enum(*a) = [:foo, a]; def each = yield(1); end
class Sub < Foo; end
class Bar; def each; yield 7; yield 8; end; end
class Baz; def enum_for(m = :each, *r, &b) = [m, r, b ? b.call : nil]; end
xs = [Foo.new, Sub.new, Bar.new, [1, 2], {a: 1}, 1..2, nil]
xs.each_with_index { |v, i| t("e#{i}") { r = v.to_enum(:each); r.is_a?(Array) ? r : r.to_a } unless v.nil? }
xs.each_with_index { |v, i| t("n#{i}") { r = v.to_enum; r.is_a?(Array) ? r : r.to_a } unless v.nil? }
[Baz.new, [1, 2], Bar.new].each_with_index { |v, i| t("f#{i}") { r = v.enum_for; r.is_a?(Array) ? r : r.to_a } }
[Baz.new, [1, 2]].each_with_index { |v, i| t("m#{i}") { r = v.enum_for(:map); r.class } }
t("d") { Foo.new.to_enum(:x, 2) }
t("d") { [3].to_enum(:each).next }
t("d") { [3, 4].each_slice(1).to_a }
t("s") { nil&.to_enum(:each) }
module Mm
  X = [Foo.new, [1, 2]].map { |v| v.to_enum(:each).class }
end
p Mm::X
class Sup
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b)
    return to_enum(:each) unless b
    @a.each(&b)
    self
  end
  def to_enum(m = :each, *a) = super
end
t("a") { Sup.new(1, 2).each.to_a }
t("b") { Sup.new(1, 2).to_enum(:each).next }
class Self1
  def initialize(*a) = @a = a
  def each(&b)
    return to_enum(:each) unless b
    @a.each(&b)
    self
  end
  def to_enum(m = :each, *a) = [:own, m]
end
t("c") { Self1.new(1, 2).each }
