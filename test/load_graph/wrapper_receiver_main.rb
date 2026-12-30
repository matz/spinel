# the method that does the require takes the path from any receiver; a method that only hands it on, from none,
# self or its class, its module or class by name, a new of the class, and any constant for a module's mixin
module Loader
  def self.load_it(n) = require_relative(n)
  def self.by_self(n) = self.load_it(n)
  def self.by_bare(n) = load_it(n)
end
def by_const(n) = Loader.load_it(n)
def by_scoped(n) = ::Loader.load_it(n)
class Plugins
  def load_one(n) = require_relative(n)
end
def by_new(n) = Plugins.new.load_one(n)
def by_instance_class(n) = Holder.new.load_it(n)
class Holder
  def self.pull(n) = require_relative(n)
  def self.hand(n) = pull(n)
  def load_it(n) = self.class.hand(n)
end
STORE = Plugins.new
def by_constant_object(n) = STORE.load_one(n)
def by_local(n)
  k = Loader
  k.load_it(n)
end
module Helpers
  def pull(n) = require_relative(n)
  def forward(n) = pull(n)
end
class Extended
  extend Helpers
end
class Included
  include Helpers
end
def by_extend(n) = Extended.forward(n)
def by_include(n) = Included.new.forward(n)
class App
  def initialize(plugins) = @plugins = plugins
  def add(n) = @plugins.load_one(n)
end

Loader.by_self("wrapper_recv_self")
Loader.by_bare("wrapper_recv_bare")
by_const("wrapper_recv_const")
by_scoped("wrapper_recv_scoped")
by_new("wrapper_recv_new")
App.new(Plugins.new).add("wrapper_recv_object")
by_instance_class("wrapper_recv_instance_class")
by_constant_object("wrapper_recv_constant_object")
by_local("wrapper_recv_local")
by_extend("wrapper_recv_extend")
by_include("wrapper_recv_include")
p [WrapRecvSelf, WrapRecvBare, WrapRecvConst, WrapRecvScoped, WrapRecvNew, WrapRecvObject,
   WrapRecvInstanceClass, WrapRecvConstantObject, WrapRecvLocal, WrapRecvExtend, WrapRecvInclude].map(&:hi)
