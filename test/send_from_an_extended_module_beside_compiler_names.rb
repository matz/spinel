# A computed send in an extended module lowers beside the names the compiler
# writes itself: a C extension's call stubs (racc) and the code of a mixin
# hook's class_eval block. The program's own method of a similar name counts.
require "racc/parser"

module Hooked
  def self.included(base)
    base.class_eval do
      attr_reader :hooked
      @label = self.name

      def self.label = @label
    end
  end
end

class User
  include Hooked
end

module Base
  def config = {handler: :ping}
  def go(options) = send(options[:handler] || config[:handler], 1)
  def ping(a) = [:ping, a]
end

module M
  extend Base
  def self.__cext_dispatch_mine(a) = [:mine, a]
  class << self
    alias __spinel_detached __cext_dispatch_mine
  end
end

p M.go({})
p M.go({handler: :__cext_dispatch_mine})
p M.go({handler: :__spinel_detached})
p User.new.hooked, User.label
