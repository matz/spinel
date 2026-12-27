# private and public at the top level act on Object: a name Object has no method of raises NameError, a class method
# of main's own among them, and one it has by any way does not
module Mixed; def mixed = 1; end
include Mixed
class Object; attr_reader :read; def opened = 2; end
module Kernel; def kernel_one = 3; end

def a = 1
begin
  private :nosuch
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
begin
  public :a, :zork
rescue NameError => e
  puts e.message
end
def self.x = 1
begin
  private :x
rescue NameError => e
  puts e.message
end
begin
  private def self.y = 1
rescue NameError => e
  puts e.message
end
begin
  v = (public :nah)
rescue NameError => e
  puts e.message
end

private :mixed, :read, :opened, :kernel_one
private :puts, :print, :to_s, :require, :Integer, :lambda, :freeze, :method_missing, :initialize_copy
private def late = 4
alias again late
private :again
p x, y, late, again
