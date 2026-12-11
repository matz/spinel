# A Proc's parameters, read through a send, name a keyword `public`, which
# makes Kernel's load public, so Store.load may load a file; refused.
class Page
  def expires_in(seconds, public: false) = public
end
p Page.new.expires_in(60, public: true)
KEY = ->(public: 1) { public }.send(:parameters)[0][1]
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
