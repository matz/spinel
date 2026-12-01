# A `self.` call is the bare call of a top-level def only where nothing answers ahead of Object: not the Module and
# Class methods of a class or module self, nor a builtin module a class includes. (`name`, `superclass`, `new`,
# `between?`, `clamp` and `map` below are such names; `helper` and `mapx` are not.)
def name = :top
def superclass = :tsup
def new = :tnew
class K
  def self.n = self.name
  def self.s = self.superclass
  def self.mk = self.new
  p self.name
end
module M; def self.n = self.name; end
p K.n, K.s, K.mk.class, M.n

def helper2(*a) = [:top, a]
class K
  def self.h = self.helper2(1)
  def self.h2 = [self.helper2, self.helper2(2)]
  p self.helper2
end
module M; def self.h = self.helper2(3); end
p K.h, K.h2, M.h

def between?(a, b) = :top
def clamp(a, b) = :tclamp
class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def go = self.between?(V.new(0), V.new(5))
  def cl = self.clamp(V.new(0), V.new(1)).v
end
p V.new(3).go, V.new(3).cl
def mapx = :top_mapx
def map = :top_map
def first = :top_first
class E
  include Enumerable
  def each; yield 1; yield 2; end
  def a = self.map { |x| x + 1 }
  def b = self.first
  def c = self.mapx
end
p E.new.a, E.new.b, E.new.c
