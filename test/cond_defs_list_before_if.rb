class Ev
  p instance_methods(false)
  p new.respond_to?(:now)
  if GC.respond_to?(:total_time)
    def now = 1
  else
    def now = 0
  end
  p instance_methods(false)
end
p Ev.new.respond_to?(:now)
class Ev2
  def self.peek = Ev2.new.respond_to?(:later)
  p peek
  if GC.respond_to?(:total_time)
    def later = 1
  else
    def later = 0
  end
  p peek
end
