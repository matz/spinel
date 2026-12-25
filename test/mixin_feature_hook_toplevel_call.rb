# A feature hook that calls a method of the program's top level, one that
# does not reach self, before its super is spliced as the others are: its
# const_set gives the includer the constant.
def id(v) = v
module Tagged
  def self.append_features(base)
    label = "tag:#{id(base.name.downcase)}"
    super
    base.const_set(:LABEL, label)
  end
  def label = self.class::LABEL
end
class Post
  include Tagged
end
class Note
  include Tagged
end
p Note.new.label, Post::LABEL
