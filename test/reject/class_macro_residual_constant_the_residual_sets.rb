# A class-body macro, its def in module Lib::Macros, leaves as written a
# statement that sets Todo::X and then reads X (`[Todo.const_set(:X, :own),
# X]`). Ruby reads X in the def's scopes, which never see Todo::X: the
# top-level one (CRuby: [[:own, :top]] "a"). Written into the class body,
# the read would find Todo::X. The program writes a second constant of the
# name, so the read is not taken; refused.
X = :top
module Lib
  module Macros
    def log = (@log ||= [])
    def mac(name)
      log << [Todo.const_set(:X, :own), X]
      define_method(name) { name.to_s }
    end
  end
end
class Todo
  extend Lib::Macros
  mac :a
end
p Todo.log
p Todo.new.a
