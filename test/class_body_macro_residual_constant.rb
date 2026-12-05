# A statement a class-body macro leaves as written (a residual) reads a
# constant, and the macro's def stands in another lexical scope than the
# class body. Ruby reads it in the def's scopes; written into the class
# body, it reads the body's. Where both find the same constant at the
# call's point, and the program writes no other constant of its name (a
# reopening of the module aside), it is written as is: a path from the top
# (`Lib::HasMany`), a rooted one, the same constant in two classes, a
# helper the macro calls, and a module opened by its path.
module Lib
  HasMany = Struct.new(:name)
  module Macros
    def has_manys = (@has_manys ||= [])
    def has_many(name)
      has_manys << Lib::HasMany.new(name.to_s)
      define_method(name) { name.to_s }
    end

    def rooted(name)
      has_manys << ::Lib::HasMany.new(name.to_s)
      define_method(name) { name.to_s }
    end
  end

  module Helpers
    def note(n) = has_manys << Lib::HasMany.new(n)
  end
end

module Lib::Opened
  include Lib::Helpers
  def has_manys = (@has_manys ||= [])
  def opened(name)
    note(name.to_s)
    define_method(name) { name.to_s }
  end
end

class Todo
  extend Lib::Macros
  has_many :comments
  rooted :tags
end

class Post
  extend Lib::Macros
  has_many :replies
end

class Note
  extend Lib::Opened
  opened :pins
end

p Todo.has_manys
p Todo.new.comments, Todo.new.tags
p Post.has_manys, Post.new.replies
p Note.has_manys, Note.new.pins
