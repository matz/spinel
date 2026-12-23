# A thread's block that writes a parameter of the method it is in, the
# method naming the parameter nowhere else.
def tw_run(label)
  Thread.new do
    Thread.new do
      x = label
      label = x
    end
  end
end
tw_run("x").join
puts "ok"

def tw_count(n)
  Thread.new { n += 1 }.join
  n
end
p tw_count(4)

def tw_name(label)
  Thread.new { label = label + "!" }.value
end
p tw_name("hi")
