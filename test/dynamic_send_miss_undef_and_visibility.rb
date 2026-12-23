# A send by a run-time name where a class with a method_missing loses the name by undef_method, or has it made private
# while the program runs: method_missing takes the name there, and public_send alone where it is private.
class Plain
  def size = 2
  def other = 3
end
class Hook
  def size = :hook_size
  def other = :hook_other
  def method_missing(name, *args) = [:hook, name, args]
  def respond_to_missing?(*) = true
end
class Gone < Hook
  undef_method :size
end
class Shut < Hook
  def self.shut(n) = private(n)
end
def call_send(o, m, *args) = o.__send__(m, *args)
def call_public(o, m, *args) = o.public_send(m, *args)
all = [Plain.new, Hook.new, Gone.new, Shut.new]
show = -> { %i[size other third].each { |n| all.each { |o| p [n, (call_send(o, n) rescue $!.class), (call_public(o, n) rescue $!.class)] } } }
show.call
Shut.shut(:other)
show.call
