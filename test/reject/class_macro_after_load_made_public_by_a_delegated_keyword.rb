# A delegator of a call's name forwards its keywords to a method that takes
# them in a Hash, so a call with a keyword `public` may hand back the Symbol
# and Store.load may load a file; refused.
require "forwardable"
class Options
  def merge(**options) = options
end
class Page
  extend Forwardable
  def initialize = @options = Options.new
  def expires_in(seconds = 0, public: false) = public
  def_delegator :@options, :merge, :expires_in
end
KEY = Page.new.expires_in(public: true).keys[0]
begin
  Object.to_enum(KEY, :load).to_a
rescue NoMethodError
end
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end
module Store; end
class Todo
  extend Macros
  def initialize = @h = {title: 1, body: 2}
  def self.declare(n) = Store.respond_to?(:load) && Store.load("./#{n}.rb")
  attribute :title
  attribute :body
end
p Todo.new.title
