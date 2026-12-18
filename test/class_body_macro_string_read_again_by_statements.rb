# A class-body macro hands a String it made to a method of the class
# (`keep(fk)`), then calls another macro with a String of its own and hands
# the first one on again (a belongs_to which declares its foreign key). Both
# statements are left as written and read the one local, so what the first
# does to the String the second sees; the macro between them read nothing of
# it. It was refused: any macro called after `keep(fk)`, and any later read of
# the String, was taken to have read the bytes `keep` may change. So was any
# statement of belongs_to's after attribute, whose own statement (`note`) is
# handed a String the macro that called it never holds; and a define_method
# named by an interpolation of a String handed on (`"#{name}="`).
module Macros
  def attribute(name, type)
    note(name.to_s, type)
    define_method(name) { name.to_s }
    define_method("#{name}=") { |v| write(name.to_s, v) }
  end

  def belongs_to(name, key: nil)
    fk = key.nil? ? "#{name}_id" : key.to_s
    keep(fk)
    if key.nil?
      attribute "#{name}_id", :integer
    else
      attribute key, :string
    end
    restore(fk)
    list << [name.to_s, fk]
    define_method(name) { fk }
  end
end
class Base
  extend Macros
  def self.list = (@list ||= [])
  def self.kept = (@kept ||= [])
  def self.notes = (@notes ||= [])
  def self.note(n, t) = notes << [n, t]
  def self.keep(k) = kept << k
  def self.restore(k) = k << "!"
  def write(n, v) = p([n, v])
end
class Comment < Base
  belongs_to :post
  belongs_to :user, key: :owner
end
p Comment.notes, Comment.kept, Comment.list
p Comment.instance_methods(false).sort
p Comment.new.post_id, Comment.new.owner, Comment.new.post, Comment.new.user
p Comment.new.post.equal?(Comment.kept[0]), Comment.list[0][1].equal?(Comment.kept[0])
c = Comment.new
c.post_id = 1
c.owner = "x"
