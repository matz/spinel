class SLoader; end
class << SLoader
  def load_it(n) = require_relative(n)
  def s_b(n) = require_relative(n)
  def s_a(n) = s_b(n)
end
def call_s_direct(n) = SLoader.load_it(n)
def call_s_fwd(n) = SLoader.s_a(n)

class SelfOuter
  class << self
    def so_b(n) = require_relative(n)
    def so_a(n) = so_b(n)
  end
end
def call_so(n) = SelfOuter.so_a(n)

class NLoader; end
class Outer
  class << NLoader
    def n_b(n) = require_relative(n)
    def n_a(n) = n_b(n)
  end
end
def call_nl(n) = NLoader.n_a(n)

anon_cls = Class.new do
  def anon_load(n) = require_relative(n)
end
class AnonApp
  def initialize(l) = (@l = l)
  def run(n) = @l.anon_load(n)
end

NamedBuilder = Class.new do
  def nb_b(n) = require_relative(n)
  def nb_a(n) = nb_b(n)
end
def call_nb(n) = NamedBuilder.new.nb_a(n)

NamedModBuilder = Module.new do
  def nm_b(n) = require_relative(n)
  def nm_a(n) = nm_b(n)
end
class NMHost
  include NamedModBuilder
end
def call_nm(n) = NMHost.new.nm_a(n)

call_s_direct("wrapper_own_s_direct")
call_s_fwd("wrapper_own_s_fwd")
call_so("wrapper_own_self")
call_nl("wrapper_own_nested")
AnonApp.new(anon_cls.new).run("wrapper_own_anon_cls")
call_nb("wrapper_own_named_cls")
call_nm("wrapper_own_named_mod")
p [WrapOwnSDirect, WrapOwnSFwd, WrapOwnSelf, WrapOwnNested,
   WrapOwnAnonCls, WrapOwnNamedCls, WrapOwnNamedMod].map(&:hi)
