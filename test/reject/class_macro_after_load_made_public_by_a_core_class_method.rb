# A core class's own method takes a call's keyword `public` in a Hash, though
# the program's of the name binds it, so Store.load may load a file; refused.
class Page
  def try_convert(public: false) = public
end
KEY = Hash.try_convert(public: true).keys[0]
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
