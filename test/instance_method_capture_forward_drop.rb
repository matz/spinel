class Root
  def f = :root
end
class Parent < Root
  def f = :parent
  def self.drop
    remove_method :f
    nil
  end
end
class Child < Parent
  private :f
end

klass = ARGV.empty? ? Child : Parent
read = -> { klass.instance_method(:f) }
saved = read.call
p saved.owner, saved.bind_call(Child.new)
Parent.drop
current = read.call
p current.owner, current.bind_call(Child.new)
p saved.owner, saved.bind_call(Child.new)
