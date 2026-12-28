# A class's own exit takes the count it declares, and Kernel's abort beside
# it still refuses two arguments.
class Door
  def exit(a, b) = "door #{a} #{b}"
  def go = exit(1, 2)
  def leave
    exit(3, 4)
    abort("x", "y")
  end
end
p Door.new.go
begin
  Door.new.leave
rescue ArgumentError => e
  puts e.message
end

def last_statement(n)
  exit(n, n) if n > 0
end
begin
  last_statement(1)
rescue ArgumentError => e
  puts e.message
end
