# A bare super passes a keyword `public` on to a `**rest`, whose Symbol the
# program reads back and runs, so Store.load may load a file; refused.
class Front
  def expires(seconds, **rest) = rest
  def expires_in(seconds, public: false) = public
end
class Page < Front
  def expires(seconds, public: false) = super
end
KEY = Page.new.expires(60, public: true).keys[0]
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
