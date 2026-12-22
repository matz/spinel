# A subclass of a Struct class whose each the program wrote runs that each
Base = Struct.new(:a, :b) do
  def each; yield send(:a); yield send(:b); yield a; yield b; yield public_send(:b); yield self.b; end
end
class C < Base; end
r = []; Base.new(1, 2).each { |v| r << v }; p r
r = []; C.new(1, 2).each { |v| r << v }; p r

class D < Struct.new(:a, :b); def each; yield 1; yield 2; yield 3; end; end
class E < D; end
class F < E; end
r = []; E.new(1, 2).each { |v| r << v }; p r
r = []; F.new(1, 2).each { |v| r << v }; p r
p F.new(1, 2).to_a

class G < Struct.new(:x, :y); end
class H < G; end
r = []; H.new(5, 6).each { |v| r << v }; p r

class Opts < Struct; def each; members.each { |k| yield(k, send(k)) }; end; end
S1 = Opts.new(:a, :b)
class S2 < S1; end
S2.new(1, 2).each { |k, v| p [k, v] }
class S3 < S1; def a = 99; end
S3.new(1, 2).each { |k, v| p [k, v] }

class B2 < Base; def a = super + 100; end
r = []; B2.new(1, 2).each { |v| r << v }; p r
class B3 < Base; def b = 7; end
r = []; B3.new(1, 2).each { |v| r << v }; p r
