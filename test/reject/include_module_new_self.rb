# A class method that includes a module made from its arguments is refused where
# the call would do something else as a statement of the class body: a Module of
# the program's own stands before the builtin's, a super is the method's, or a
# block with another self defines a method.
# spinel: reject-subclass: block that captures outer locals
module Macros
  class Module
    def self.new
      puts "marker"
      ::Module.new
    end
  end
  def with_own_module(name) = include(Module.new { attr_reader name })
end
class Post
  extend Macros
  def self.itself(name)
    include(Module.new(*(super(); [])) { attr_reader name })
  end
  def self.once(name)
    include(Module.new { Post.singleton_class.class_eval { define_method(:once) { |_n| nil } }; attr_reader name })
  end
  with_own_module :a
  itself :b
  once :c
  once :d
end
p %i[a b c d].map { |n| Post.new.respond_to?(n) }
