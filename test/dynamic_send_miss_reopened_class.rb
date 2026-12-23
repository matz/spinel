# A class reopened after a send by a run-time name: a name it adds is answered from then on, and a name no class
# answers still goes to method_missing.
class Plain
  def size = 2
end
class Hook
  def method_missing(name, *args) = [:hook, name, args]
  def respond_to_missing?(*) = true
end
def call_send(o, m, *args) = o.__send__(m, *args)
all = [Plain.new, Hook.new]
p all.map { |o| call_send(o, :size) }
class Hook
  def later = :later
end
class Plain
  def later = :plain_later
end
p all.map { |o| call_send(o, :later) }
p all.map { |o| call_send(o, :size) }
p call_send(all[1], :never, 1, 2)
