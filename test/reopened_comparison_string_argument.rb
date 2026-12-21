class Float
  def !=(other)
    other << "!"
    false
  end
end

def arg(s)
  puts "arg"
  s
end

a = [1.0]
s = +"hi"
p a[0] != arg(s)
p a[1] != arg(s)
p s
