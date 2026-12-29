# A class method that only includes or prepends a module it makes from its
# arguments, called with literals in a class body.

class Model
  def self.fields(*names)
    include(Module.new do
      names.each { |n| define_method(n) { "f:#{n}" } }
    end)
  end
  def self.flag(name) = include(Module.new { define_method("#{name}?") { name } })
end

# the module's methods are behind the class's own
class Post < Model
  fields :title, :body
  fields :date
  flag :draft
  def title = super.upcase
end
class Tag < Model
  fields "label"
end
p Post.new.title, Post.new.body, Post.new.date, Post.new.draft?
p Tag.new.label, Tag.new.respond_to?(:title), Post.ancestors.size - Tag.ancestors.size

# called in the class that defines it
class Own
  PREFIX = "own"
  def self.field(name)
    include(Module.new { define_method(name) { "#{PREFIX} #{name}" } })
  end
  field :a
  field :b
end
p Own.new.a, Own.new.b

# from an extended module
module Getters
  def getters(prefix, *names)
    include(Module.new do
      names.each { |n| define_method("#{prefix}_#{n}") { n } }
    end)
  end
end
class User
  extend Getters
  getters "get", :name, :age
  getters "peek", :name
end
p User.new.get_name, User.new.get_age, User.new.peek_name

# prepended: the module's methods are ahead of the class's own
class Job
  def self.traced(*names)
    prepend(Module.new { names.each { |n| define_method(n) { |x| "<#{super(x)}>" } } })
  end
  traced :go, :stop
  def go(x) = "go #{x}"
  def stop(x) = "stop #{x}"
end
p Job.new.go(1), Job.new.stop(2)
