# A class-body macro whose hook calls a module's own `load`, in a program that passes a keyword named `public`:
# the call binds it to a parameter, so no Symbol is left that could make Kernel's load public
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

module Store
  def self.load(text) = text.upcase
end

class Page
  def expires_in(seconds, public: false, protected: nil) = public ? "public, max-age=#{seconds}" : "max-age=#{seconds}"
  def cache(seconds, public: false) = expires_in(seconds, public: public, protected: 1)
end

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << Store.load(name.to_s)
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
p Page.new.expires_in(60, public: true), Page.new.cache(5)
