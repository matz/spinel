# An attr_* call in an inherited class method that passes its block on
# defines the accessors on the class that calls the method only, though
# the program has mixin hooks that define: include, extend and prepend
# call those hooks, and each of these calls defines by itself.
class Proxy
  def initialize = @params = []
  def add(name, &block) = @params << name
  attr_reader :params
end

class Base
  def self.proxy = (@proxy ||= Proxy.new)
  def self.config_param(name, &block)
    proxy.add(name, &block)
    attr_accessor(:path)
  end
end

class C < Base
  config_param :path
end

class C2 < C; end

module Conf
  def self.included(mod) = mod.extend(Ops)
  module Ops
    def opt = :opt
  end
end

module Ext
  def self.extended(mod) = mod.attr_accessor(:ext)
end

module Pre
  def self.prepended(mod) = mod.define_method(:pre) { :pre }
end

class Other
  include Conf
  extend Ext
  prepend Pre
end

c = C.new
c.path = "/tmp"
p c.path, C.proxy.params
p C.instance_methods(false).sort, C2.instance_methods(false).sort, Base.instance_methods(false).sort
p C2.method_defined?(:path), C2.instance_method(:path).owner, Base.method_defined?(:path)
o = Other.new
o.ext = 1
p Other.opt, o.pre, o.ext, Other.instance_methods(false).sort
