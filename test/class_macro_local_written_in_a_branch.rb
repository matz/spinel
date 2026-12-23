# A class-body macro writes a String local in a branch of an if, an unless or
# an elsif, and a statement the macro leaves to run reads it. The branch the
# macro's run took is known, so the local is written where the call stands, as
# one a statement of the macro's own body writes is.

class Base
  def self.kept = (@kept ||= [])
  def self.seen = (@seen ||= [])
end

module Macros
  def children(name, dependent: nil)
    mode = nil
    unless dependent.nil?
      mode = dependent.to_s
      raise ArgumentError, "unknown dependent: #{dependent}" unless mode == "destroy" || mode == "delete_all"
    end
    kept << [name.to_s, mode]
    define_method(name) { "#{name} #{mode}" }
  end

  def column(name, type: nil, as: nil)
    if type.nil?
      kind = "any"
    elsif type == :int
      kind = type.to_s
    else
      kind = as.to_s
    end
    kept << kind
    seen << kind
    define_method(name) { kind }
  end

  # the caller's local and the called macro's share a name
  def pair(name, key: nil)
    mode = nil
    mode = key.to_s if key
    children("#{name}_all", dependent: :destroy)
    seen << mode
    define_method(name) { mode }
  end
end

class Todo < Base
  extend Macros
  children :comments, dependent: :destroy
  children :tags, dependent: :delete_all
  children :notes
end
p Todo.kept
t = Todo.new
p t.comments, t.tags, t.notes

class Row < Base
  extend Macros
  column :a
  column :b, type: :int
  column :c, type: :other, as: :text
end
p Row.kept, Row.new.b, Row.new.c
# one object, as in the macro
p Row.kept[1].equal?(Row.seen[1])
Row.kept[1] << "eger"
p Row.seen

class Both < Base
  extend Macros
  pair :x, key: :k
  pair :y
end
p Both.kept, Both.seen, Both.new.x, Both.new.x_all, Both.new.y
