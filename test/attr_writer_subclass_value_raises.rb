# A writer only a subclass defines is reached through the receiver's class
# at run time. Its value may be a call no class answers, which raises
# before any write. (The branch is not taken here: ArticleRow is defined
# nowhere, and the row is a CommentRow.)
class Base
  def self.from_row(row)
    instance = new
    if (Object.new; row).is_a?(CommentRow)
    elsif ("emi".dup; row).is_a?(ArticleRow)
      (Object.new; instance).title = ("emi".dup; (Object.new; row).title)
    end
  end
end
class Comment < Base
end
class Article < Base
  attr_accessor :title
end
class CommentRow
  def initialize(c); @commenter = c; end
end
p Comment.from_row(("emi".dup; CommentRow.new(("emi".dup; "alice"))))
