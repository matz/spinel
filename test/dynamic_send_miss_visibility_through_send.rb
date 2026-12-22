# private, public and private_class_method called through send while the program runs: a send by a run-time name then
# reaches the method or method_missing by the visibility in force.
class Plain
  def size = 2
end
class Hook
  def size = :hook_size
  private def inner = :inner
  def self.make = :made
  def self.method_missing(name, *args) = [:class_hook, name, args]
  def self.respond_to_missing?(*) = true
  def method_missing(name, *args) = [:hook, name, args]
  def respond_to_missing?(*) = true
end
def call_send(o, m, *args) = o.__send__(m, *args)
def call_public(o, m, *args) = o.public_send(m, *args)
all = [Plain.new, Hook.new]
show = -> { %i[size inner].each { |n| all.each { |o| p [n, (call_send(o, n) rescue $!.class), (call_public(o, n) rescue $!.class)] } } }
show.call
Hook.send(:private, :size)
show.call
Hook.send(:public, :size)
Hook.send(:public, :inner)
show.call
p call_public(Hook, :make)
Hook.send(:private_class_method, :make)
p call_public(Hook, :make), call_send(Hook, :make)
