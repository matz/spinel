# In a begin body with a rescue clause: a program's own alias_method makes no
# alias, one that raises skips the alias after it, and so does an undef ahead
# of an alias.
module Refuses
  def alias_method(new_name, old_name) = raise(NameError, "refused #{new_name}")
end
class Extended
  extend Refuses
  def m = 1
  begin
    alias_method :n, :m
    alias o m
  rescue NameError => e
    puts e.message
  end
end
p Extended.new.respond_to?(:n), Extended.new.respond_to?(:o)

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
