class Ghost
  def method_missing(n, *a)
    puts "mm #{n} #{a.inspect}"
    :mm
  end
end
g = Ghost.new
g.foo = 5
puts "after"
g[1] = 2
puts "done"
