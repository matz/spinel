# A send of a computed name on `self.class`, or on self in a class method,
# runs class methods of that class and those below it: the macro of the name
# another class has is not reached by it.
class Base
  def self.limit(n)
    define_method(:limit) { n }
  end
  def limit = 1
end
class Small < Base
  limit 3
end
class App
  def self.title = :app
  def self.set(options) = options.each_pair { |name, value| send(name, *value) }
  def self.mode(x) = p([self, x])
  def self.level(x) = p([:level, x])
  def ask(name) = self.class.send(name)
end
class Sub < App
  def self.title = :sub
  def self.mode(x) = p([:sub, x])
  def self.only = :only
end
class Object
  def shout(x) = p([:shout, self, x])
end
p Base.new.limit, Small.new.limit
p App.new.ask(:title), Sub.new.ask(:title), Sub.new.ask(:only), Sub.new.ask(:name)
App.set({ mode: 1, level: 2, shout: 3 })
Sub.set({ mode: 4, level: 5, shout: 6 })
begin
  App.new.ask(:only)
rescue NoMethodError => e
  puts e.message
end
begin
  App.set({ nope: 1 })
rescue NoMethodError => e
  puts e.message
end
