class Parent
  def run = 1
end

class Child < Parent
  def self.method_added(name) = p [:added, name]
  def self.method_removed(name) = p [:removed, name]
  private :run
  public :run
end

name = :run
inherit = false
p Child.public_method_defined?(name, inherit)
class Child
  remove_method :run
end
p Child.public_method_defined?(name, inherit)
p Child.new.run

# After removal a fresh change installs a new entry.
class Child
  protected :run
end
p Child.protected_method_defined?(name, inherit)
class Child
  remove_method "run"
end
p Child.protected_method_defined?(name, inherit)

# Repeating the inherited visibility never creates a local method.
class Same < Parent
  public :run
end
begin
  class Same
    remove_method :run
  end
rescue NameError => error
  p error.message
end

module Shared
  def act = 2
end
begin
  class Host
    include Shared
    def self.method_added(name) = p name
    private :act
  end
rescue NameError
  p :missing
end

class Row < Struct.new(:key)
  def self.method_added(name) = p name
  private :key
  p :changed
  public :key
end
