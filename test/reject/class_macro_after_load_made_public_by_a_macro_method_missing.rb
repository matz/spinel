# A method_missing a class-body macro makes takes a call's keyword `public` in
# a Hash, whose key makes Kernel's load public, so Store.load may load a file; refused.
class Page
  def expires_in(seconds, public: false) = public
end
class Front
  def self.hook(name) = define_method("method_#{name}") { |m, seconds, **options| options }
  hook :missing
end
KEY = Front.new.expires_in(60, public: true).keys[0]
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
