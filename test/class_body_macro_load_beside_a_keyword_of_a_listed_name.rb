# A class-body macro whose hook calls a module's own `load`, in a program that passes a keyword named `public`
# to a method whose name a String of the program also spells (a list of names read with include?): the
# method is made by its defs alone, so the call binds the keyword to a parameter and leaves no Symbol that
# could make Kernel's load public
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
  NON_ACTIONS = ["expires_in", "cache"]
  def self.action?(n) = !NON_ACTIONS.include?(n)
  def expires_in(seconds, public: false) = public ? "public, max-age=#{seconds}" : "max-age=#{seconds}"
  def cache(seconds, public: false) = !expires_in(seconds, public: public).empty?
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
p Page.action?("show"), Page.action?("cache")

# an attribute of the name takes no keywords, and a Symbol that spells it
# makes no method
class Settings
  attr_reader :expires_in
  def initialize = @expires_in = 5
end

p Settings.new.expires_in, Settings.new.respond_to?(:expires_in)
