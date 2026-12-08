# A class-body macro's residual reads a constant (`Lib::HasMany`) of a
# module the program reopens after the macro call (`module Lib` below the
# class). The walk has not reached that header when the macro runs, but a
# plain top-level `module Lib` reopens the module the first one made, so
# the residual is written as is.
module Lib
  HasMany = Struct.new(:name)
  module Macros
    def has_manys = (@has_manys ||= [])
    def has_many(name)
      has_manys << Lib::HasMany.new(name.to_s)
      define_method(name) { name.to_s }
    end
  end
end

class Todo
  extend Lib::Macros
  has_many :comments
end

module Lib
  module Extra
    def self.hi = "extra"
  end
end

class Lib::Later
  def self.hi = "later"
end

p Todo.new.comments
p Todo.has_manys
p Lib::Extra.hi
p Lib::Later.hi
