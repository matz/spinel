# A class-body macro, its def in module Lib::Macros, sets a constant on
# self (`const_set(:X, :own)`) and then reads X in a statement it leaves as
# written. Ruby reads X in the def's scopes, which never see Todo::X: the
# top-level one (CRuby: [:top] "a" :own). Written into the class body after
# the const_set, the read would find Todo::X; refused.
X = :top
module Lib
  module Macros
    def log = (@log ||= [])
    def mac(name)
      const_set(:X, :own)
      log << X
      define_method(name) { name.to_s }
    end
  end
end
class Todo
  extend Lib::Macros
  mac :a
end
p Todo.log, Todo.new.a, Todo::X
