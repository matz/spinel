# spinatra/main.rb -- the classic style: an app at the top level of a file.
#
#   set :title, "My Blog"
#   get("/") { "welcome to #{settings.title}" }
#
# The app is Spinatra::Application. `set` gives it a class method for
# each setting, in the way of Sinatra: a define_method on the singleton
# class, with a name of the run. Spinel does not compile that call, so
# `xpin compile --select` gives it to the interpreter, and the interpreter
# alone has the method. The code that reads a setting is thus code that
# the interpreter runs: a file of the app that the program loads.
#
#   helpers Format
#
# `helpers` gives the methods of its modules to each block of the app, in
# the way of Sinatra: an include in a class method. Spinel does not
# compile that call either, and the interpreter alone has the modules
# among the ancestors of the app. A block of the app calls their methods.
#
#   helpers do
#     def shout(text) = text.upcase
#   end
#
# `helpers` with a block is a class_eval of the block, in the way of
# Sinatra. Spinel compiles that call in a program that has no def in a
# proc, in a lambda or in a block that a method stores. The block is one
# of the file that the program loads, so the interpreter runs it and has
# its methods. This file gives `helpers` of spinatra.rb the modules too.

require_relative "../spinatra"

module Spinatra
  class Base
    def self.set(option, value)
      singleton_class.class_eval do
        define_method(option) { value }
        define_method("#{option}?") { !!value }
      end
      self
    end

    def self.enable(option) = set(option, true)
    def self.disable(option) = set(option, false)

    def self.helpers(*extensions, &block)
      class_eval(&block) if block
      include(*extensions) if extensions.any?
      self
    end

    # the app of the request, which has the settings
    def settings = self.class
  end

  class Application < Base
  end
end

def set(option, value) = Spinatra::Application.set(option, value)
def enable(option) = Spinatra::Application.enable(option)
def disable(option) = Spinatra::Application.disable(option)
def helpers(*extensions, &block) = Spinatra::Application.helpers(*extensions, &block)
def get(path, &block) = Spinatra::Application.get(path, &block)
def post(path, &block) = Spinatra::Application.post(path, &block)
def put(path, &block) = Spinatra::Application.put(path, &block)
def delete(path, &block) = Spinatra::Application.delete(path, &block)
def before(path = "*", &block) = Spinatra::Application.before(path, &block)
def after(path = "*", &block) = Spinatra::Application.after(path, &block)
def not_found(&block) = Spinatra::Application.not_found(&block)
def error(klass, &block) = Spinatra::Application.error(klass, &block)
