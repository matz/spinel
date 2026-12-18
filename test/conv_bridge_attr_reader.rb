# A conversion method that is an attribute reader, met through a value
# whose class is not known where it is converted: the conversion reads the
# field, as CRuby calls the reader, for each conversion, not only #to_f.
class Ti; attr_reader :to_i; def initialize = @to_i = 9; end
class Tn; attr_reader :to_int; def initialize = @to_int = 7; end
class Ts; attr_reader :to_str; def initialize = @to_str = "12"; end
class Tf; attr_reader :to_f; def initialize = @to_f = 2.5; end
class Th; attr_reader :to_hash; def initialize = @to_hash = {a: 1}; end
class Tp; attr_reader :to_proc; def initialize = @to_proc = proc { |x| x * 2 }; end
class Tr; attr_reader :to_regexp; def initialize = @to_regexp = /ab/; end
class Tq; attr_reader :to_r; def initialize = @to_r = Rational(3, 4); end
class Tc; attr_reader :to_c; def initialize = @to_c = Complex(3, 4); end
def kw(**h) = h
[Ti.new, "3"].each { |o| p((Integer(o) rescue $!)) }
[Tn.new, "3"].each { |o| p((Integer(o) rescue $!)) }
[Ts.new, "4"].each { |o| p((Integer(o) rescue $!)) }
[Tf.new, 1].each { |o| p((Float(o) rescue $!)) }
[Th.new, {}].each { |o| p((kw(**o) rescue $!)) }
[Tp.new, :to_s].each { |o| p(([1].map(&o) rescue $!)) }
[Tr.new, "x"].each { |o| p((Regexp.try_convert(o) rescue $!)) }
[Tq.new, 1].each { |o| p((Rational(o) rescue $!)) }
[Tc.new, 1].each { |o| p((Complex(o) rescue $!)) }
