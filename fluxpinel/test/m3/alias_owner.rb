# The owner of an alias is the class that has the alias; a super in it goes on from the method
class Pa
  def gm = [:pa, (super rescue :none)]
  def self.sm = :sm
end
class Ch < Pa
  alias pa gm
  alias_method :pb, :gm
  alias al pa
  class << self; alias sa sm; end
end
p %i[pa pb al gm].map { |m| [Ch.instance_method(m).owner, Ch.new.method(m).owner, Ch.instance_method(m).name] }
p Ch.instance_methods(false).sort, Ch.new.pa, Ch.new.al
p Ch.method(:sa).owner, Ch.method(:sm).owner, Ch.sa
class Gc < Ch; alias deep al; end
p Gc.instance_method(:deep).owner, Gc.instance_method(:al).owner, Gc.new.deep
module Mo; def mm = 1; end
class Im; include Mo; alias mn mm; end
p Im.instance_method(:mn).owner, Im.instance_method(:mm).owner
o = Object.new
class << o; alias ts to_s; end
p o.method(:ts).owner == o.singleton_class
p((Ch.instance_method(:pa).bind(Pa.new).call rescue $!.class))
um = Ch.instance_method(:pa)
Ch.define_method(:again, um)
p Ch.new.again, Ch.instance_method(:again).owner
Ch.send(:remove_method, :pa)
p Ch.method_defined?(:pa)
# copies, singleton aliases and visibility
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError => e; "#{e.class} #{e.message.gsub(/0x\h+/, "")}"; end).inspect}")
class Pb; def gm = [:pb, (super rescue :none)]; def self.sm = :sm; end
class Ch < Pa; alias pa gm; class << self; alias sa sm; end; end
copy = Ch.dup
t(1) { [copy.instance_method(:pa).owner == copy, copy.instance_method(:pa).bind(copy.new).call, copy.new.method(:pa).owner == copy] }
t(2) { copy.instance_method(:pa).bind(Ch.new).call }
t(3) { [copy.method(:sa).owner == copy.singleton_class, copy.sa, copy.method(:sa).unbind.bind(copy).call] }
o = Pa.new
class << o; alias ts gm; end
c = o.clone
t(4) { [o.method(:ts).owner == o.singleton_class, c.method(:ts).owner == c.singleton_class, c.method(:ts).unbind.bind(c).call] }
t(5) { c.method(:ts).unbind.bind(o).call }
class Gc < Ch; define_method(:again, Ch.instance_method(:pa)); end
t(6) { [Gc.instance_method(:again).owner, Gc.new.again] }
t(7) { Gc.instance_method(:again).bind(Ch.new).call }
module M; def f = :ok; end
class C; extend M; class << self; alias a f; end; end
t(8) { [C.method(:a).unbind.bind(C).call, C.method(:a).owner, C.method(:f).owner, C.a] }
class C2 < C; end
t(9) { [C2.method(:a).owner, C2.method(:a).unbind.bind(C2).call] }
t(10) { C.method(:a).unbind.bind(Object).call }
class Pv < Ch; private :pa; end
t(11) { [Pv.instance_method(:pa).owner, Ch.instance_method(:pa).owner] }
class Ch3 < Pa; alias pa gm; private :pa; end
t(12) { [Ch3.instance_method(:pa).owner, Ch3.private_instance_methods(false)] }
module Mf; def self.included(b) = b.send(:alias_method, :zz, :gm); end
class Ch4 < Pa; include Mf; end
t(13) { Ch4.instance_method(:zz).owner }
class Ch5 < Ch; alias qa pa; end
t(14) { [Ch5.instance_method(:qa).owner, Ch5.instance_method(:pa).owner, Ch5.dup.instance_method(:pa).owner] }
t(15) { Ch.clone.instance_method(:pa).owner.superclass }
t(17) { d = Ch.dup.dup; [d.instance_method(:pa).owner == d, d.instance_method(:pa).bind(d.new).call] }
class Dm < Pa; define_method(:x2, Pa.instance_method(:gm)); alias x3 x2; end
t(18) { [Dm.instance_method(:x2).owner, Dm.instance_method(:x3).owner] }
# the text of an alias in the singleton class of an object and of its copies
module Mt; def mm = 1; end
y = Pa.new
y.extend(Mt)
class << y; alias z mm; alias w gm; end
s = ->(m) { m.inspect[/\A#<Method: .*?\(/].gsub(/0x\h+/, "0x") }
p s.(y.method(:z)), s.(y.method(:w)), s.(y.clone.method(:z)), s.(y.clone.clone.method(:z)), s.(y.method(:mm)), s.(y.method(:gm))
p s.(y.clone.method(:w))[/\.w/], Ch.new.method(:pa).inspect[/\A#<Method: .*?\)/], Ch.dup.method(:sm).inspect[/\.sm/]
# the copies that module_function makes
def tm(l) = puts("#{l}: #{(begin; yield; rescue StandardError => e; "#{e.class} #{e.message.gsub(/0x\h+/, "")}"; end).inspect.gsub(/0x\h+/, "").gsub(/ [^ ]*alias_owner.rb:\d+/, "")}")
module Nf; def f = :ok; def g = [:g, (super rescue :none)]; end
module Mf; include Nf; alias a f; module_function :a; alias b g; module_function :b; module_function :f; end
module Kf; include Nf; module_function; alias c f; def d = :d; alias e d; end
module Lf; include Nf; alias a f; alias z g; private :z; module_function :a, :z; def own = 1; alias own2 own; module_function :own2; end
Df = Mf.dup
Cf = Mf.clone
{ M: Mf, K: Kf, L: Lf, D: Df, C: Cf }.each do |n, m|
  %i[a b c d e f z own own2].each do |x|
    tm("#{n}.#{x} owner") { o = m.method(x).owner; [o == m.singleton_class, o == m, o == Nf] }
    tm("#{n}.#{x} bind") { m.method(x).unbind.bind(m).call }
    tm("#{n}.#{x} insp") { m.method(x) }
    tm("#{n}##{x} owner") { o = m.instance_method(x).owner; [o == m, o == Nf, m.private_method_defined?(x), m.private_instance_methods(false).include?(x)] }
    tm("#{n}##{x} insp") { m.instance_method(x) }
    tm("#{n}.#{x} other") { m.method(x).unbind.bind(Kernel).call }
  end
end
