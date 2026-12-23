# An out-of-bounds element supplies nil as self. Neither branch may
# evaluate the index or the argument twice, or reorder their effects.
class Float
  def ==(other)
    puts "Float#=="
    false
  end
  def !=(other)
    puts "Float#!="
    false
  end
end

def index(i)
  p i
  i
end

def arg
  puts "arg"
  nil
end

a = [1.0]
p a[index(0)] != arg
p a[index(1)] != arg
p a[index(0)] == arg
p a[index(1)] == arg

def clear_and_return(a)
  a.clear
  2.0
end

p a[0] != clear_and_return(a)
p a[0] != clear_and_return(a)

def compare(v)
  v.==(x: 1)
end
p compare(1.0)
p compare(nil)
