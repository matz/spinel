# A module's method_added reaches only the classes that have the module's
# singleton methods: an eval String elsewhere is still compiled.
module Added
  def method_added(name)
    super
    puts "added #{name}"
  end
end

module Delegates
  [:say, :ask].each do |name|
    module_eval "def #{name} = :#{name}"
  end
end

module Base
  def self.included(base)
    super
    base.extend Added
    base.send :include, Delegates
  end
end

class Tool
  include Base

  def run = [say, ask]
end

class Plain
  [:one, :two].each { |name| class_eval "def #{name} = 1" }

  def self.kind?(klass) = klass <= Base
end

p Tool.new.run
p Plain.new.one + Plain.new.two
p Plain.kind?(Tool)
