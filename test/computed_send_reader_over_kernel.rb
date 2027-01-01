# A computed send on self runs the reader of a name Kernel has a private function of: attr_reader, attr_accessor, an
# alias of a reader, a Struct or Data member, on the class, a superclass, a module, a subclass or the class side.
class A
  attr_reader :format, :rand, :print, :sleep, :select, :open, :puts, :p, :test, :system
  def initialize; @format = "f"; @rand = "r"; @print = 1; @sleep = 2.5; @select = [1]; @open = :o; @puts = nil; @p = true; @test = {a: 1}; @system = 9; end
  def go(n) = send(n)
  def go2(n) = __send__(n)
  def go3(n) = public_send(n)
  def go4(n) = self.send(n)
end
a = A.new
%i[format rand print sleep select open puts p test system].each do |n|
  $stdout.puts [n, a.go(n), a.go2(n), a.go3(n), a.go4(n)].inspect
end

class Base; attr_reader :rand; def initialize; @rand = "base"; @format = "x"; end; end
class Kid < Base; def go(n) = send(n); end
p Kid.new.go([:rand, :format][0])
class Up; def initialize; @format = "sub"; end; def go(n) = send(n); def go1(n, *a) = send(n, *a); end
class Low < Up; attr_reader :format; end
p Low.new.go(["for", "mat"].join)
begin; p Up.new.go(["for", "mat"].join); rescue ArgumentError => e; p e.message; end
p Up.new.go1(["for", "mat"].join, "%d", 3)
begin; p Low.new.go1(["for", "mat"].join, "%d", 3); rescue ArgumentError => e; p e.message; end
module M; attr_reader :rand; end
class Inc; include M; def initialize; @rand = :m; end; def go(n) = send(n); end
p Inc.new.go(:rand)
class Pv; def initialize; @rand = :pv; end; def go(n) = send(n); private; attr_reader :rand; end
p Pv.new.go(:rand)
begin; p Pv.new.public_send([:rand][0]); rescue NoMethodError => e; p e.class; end
class Cs; class << self; attr_accessor :format, :rand; end; self.format = "cf"; self.rand = "cr"; def self.go(n) = send(n); end
%i[format rand].each { |n| p Cs.go(n) }
S = Struct.new(:rand, :format) do def go(n) = send(n) end
%i[format rand].each { |n| p S.new(1, 2).go(n) }
D = Data.define(:rand, :test) do def go(n) = send(n) end
%i[test rand].each { |n| p D.new(rand: 1, test: 2).go(n) }

class Blk; attr_reader :format, :rand
def initialize; @format = "of"; @rand = 3; end
def all(ns) = ns.map { |n| send(n) }
def h(ns) = ns.to_h { |n| [n, send(n)] }
def args(n, *a) = send(n, *a)
def each_of; %w[format rand].each { |s| yield send(s) }; end
def w(n, v) = send("#{n}=", v)
attr_writer :rand
end
o = Blk.new
p o.all(%i[format rand]), o.h(%i[format rand]), o.args(:rand)
o.each_of { |v| p v }
o.w(:rand, 8); p o.args(:rand)
begin; p o.args(:rand, 1); rescue ArgumentError => e; p e.message; end

class E < StandardError; attr_reader :format, :rand; def initialize(m) = (super(m); @format = m; @rand = 7); def go(n) = send(n); end
begin; raise E, "boom"; rescue E => e; p e.go(:format), e.go(:rand); end
class Ar < Array; attr_reader :rand; def initialize(*) = (super; @rand = 4); def go(n) = send(n); end
p Ar.new([1]).go(:rand), Ar.new([1]).go(:size)
class Al; attr_reader :v; alias format v; alias_method :rand, :v; def initialize = @v = 6; def go(n) = send(n); end
%i[format rand v].each { |n| p Al.new.go(n) }
class Dm; define_method(:rand) { 11 }; attr_accessor :format; def go(n, *a) = send(n, *a); end
d = Dm.new; d.format = 3; p d.go(:rand), d.go(:format), d.go(:format=, 4), d.format
class Sel; attr_reader :select, :open, :test; def initialize = (@select = 1; @open = 2; @test = 3); def go(n) = send(n); end
%i[select open test].each { |n| p Sel.new.go(n) }
class Bk; attr_reader :loop, :rand; def initialize = (@loop = 1; @rand = 2); def go(n) = send(n) { 9 }; end
p Bk.new.go(:rand), Bk.new.go(:loop)
class Mm; attr_reader :rand; def initialize = @rand = 8; def method_missing(n, *) = [:mm, n]; def respond_to_missing?(*) = true; def go(n) = send(n); end
p Mm.new.go(:rand), Mm.new.go(:zork)
