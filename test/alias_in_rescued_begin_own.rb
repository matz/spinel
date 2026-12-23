# In a begin body with a rescue clause: a class's own alias_method makes no
# alias, and an undef ahead of an alias makes it raise and skip the next one.
class Own
  def self.alias_method(new_name, old_name) = puts("own #{new_name} #{old_name}")
  def m = 1
  begin
    alias_method :n, :m
  rescue NameError
    puts "not reached"
  end
end
p Own.new.respond_to?(:n)

class Undone
  def m = 1
  def w = 2
  begin
    undef m
    alias b m
    alias c w
  rescue NameError => e
    puts e.message
  end
end
u = Undone.new
p u.respond_to?(:b), u.respond_to?(:c), u.w
