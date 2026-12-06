# A class-body macro hands a String local to a statement it leaves as
# written (`Registry.add(fk)`), then names a method by it
# (`define_method(fk)`). The residual may change the String where it runs,
# so the expansion checks, just before the method is defined, that the
# local still holds the bytes the macro read; it does here, and the
# program runs as in CRuby.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << (ARGV.size > 5 ? c << "!" : c)
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.add(fk)
    define_method(fk) { fk }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false), Registry.cols, Comment.new.todo_id
