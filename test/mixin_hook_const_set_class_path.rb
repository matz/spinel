# `self.class::NAME` in a module's instance method reads the constant an
# included hook's `base.const_set(:NAME, x)` gave each includer; an includer
# the hook did not run for raises NameError as CRuby does.
module Tagged
  def self.included(base)
    base.const_set(:LABEL, "tag:#{base.name.downcase}")
  end
  def label = self.class::LABEL
end
class Post
  include Tagged
end
class Note
  include Tagged
end
class Plain
  def label = self.class::LABEL
end
p Note.new.label, Post.new.label
begin
  Plain.new.label
rescue NameError => e
  p e.class
end
