# A send by a run-time name on a receiver that may be an instance of an anonymous class or of a subclass of one: a name
# the class does not answer goes to its method_missing.
require "delegate"
class Plain
  def size = 2
  def label = "plain"
end
class Hook
  def method_missing(name, *args, &blk) = [:hook, name, args, blk&.call]
  def respond_to_missing?(*) = true
end
Anon = Class.new(Hook) do
  def label = "anon"
end
class Under < Class.new(Hook)
  def label = "under"
end
class Wrap < DelegateClass(Array)
  def label = "wrap"
end
def call_send(o, m, *args, &blk)
  o.__send__(m, *args, &blk)
rescue NoMethodError => e
  [e.class, e.name]
end
def call_public(o, m, *args)
  o.public_send(m, *args)
rescue NoMethodError => e
  [e.class, e.name]
end
bare = Class.new(Hook)
all = [Plain.new, Hook.new, Anon.new, Under.new, Wrap.new([1, 2, 3]), SimpleDelegator.new([4, 5]), bare.new]
%i[size label first other].each do |n|
  all.each { |o| p [n, call_send(o, n), call_public(o, n)] }
end
all.each { |o| p call_send(o, :take, 1) { 9 } }
