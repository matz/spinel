# A stored block read by a name computed at run time keeps its body.
module ByBoxed
  def self.append_features(base)
    super
    base.class_eval(&@boxed) if instance_variable_defined?(:@boxed)
  end
  def self.keep(&block)
    @boxed = block
  end
  keep { puts "by a boxed receiver" }
end

module ByList
  def self.append_features(base)
    super
    base.class_eval(&@listed) if instance_variable_defined?(:@listed)
  end
  def self.keep(&block)
    @listed = block
  end
  keep { puts "by instance_variables" }
end

class Includer
  include ByBoxed
  include ByList
end

boxed = [ByBoxed, Object.new][ARGV.size]
boxed.instance_variable_get(["@box", "ed"].join).call
listed = [ByList, Object.new][ARGV.size]
listed.instance_variables.each { |name| listed.instance_variable_get(name).call }
