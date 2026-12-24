class Ghost
  def method_missing(n, *a)
    puts "mm #{n} #{a.inspect}"
    :mm
  end
end
gs = [Ghost.new, {}][ARGV.size]
gs[1] = 2
p(gs[3] = 4)
puts "done"
