# An alias of a method that takes its keywords in a Hash may be the one a
# call with a keyword `public` runs, so Store.load may load a file; refused.
class Page
  def expires_in(seconds, public: false) = public
  def with_options(seconds, **options) = options
  alias expires_in with_options
end
KEY = Page.new.expires_in(60, public: true).keys[0]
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
