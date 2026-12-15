# --emit-rbs writes a class's aliases, its private methods as private and
# its class variables; a name aliased and then def'd is that def's line.
class Tag
  @@made = 0
  def name = "t"
  alias label name
  alias_method :title, :name
  alias_method :"tag-name", :name
  alias greet name
  def greet = "g"
  def self.make = (@@made += 1; new)
  class << self
    alias build make
  end
  def peek = secret
  private
  def secret = 1
end
class Note
  @@ratio = 1.5
  private_class_method def self.inner = @@ratio
  def self.outer = inner
end
t = Tag.build
p t.label, t.title, t.greet, t.peek, Note.outer
