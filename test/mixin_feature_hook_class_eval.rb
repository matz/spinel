# A feature hook that mixes in another module through a String class_eval,
# an unrelated class_eval that mixes in the same module, and a hook defined
# inside a class_eval text compile and run as in CRuby.

module Other
  def self.append_features(base)
    puts "other #{base}"
    super
  end
  def other_tag = :other
end

module Feature
  def self.append_features(base)
    puts "feature #{base}"
    base.class_eval("include Other")
    super
  end
  def tag = :ok
end

class First
  include Feature
  class_eval("include Feature")
end

class Second
  class_eval("include Feature")
end

module Maker
  def self.append_features(base)
    base.class_eval("module Inner; def self.included(b); b.include Maker; end; end")
    super
  end
  def maker_tag = :maker
end

class Third
  include Maker
end

class Third
  include Third::Inner
end

p [First.new.tag, First.new.other_tag]
p [Second.new.tag, Second.new.other_tag]
p Third.new.maker_tag
