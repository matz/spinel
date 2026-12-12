# The interpreter runs this file. It makes an object of a class of the
# program and calls its methods.
c = Counter.new(10)
puts "count: #{c.after(1)} #{Counter.made} #{$0} #{File.basename(__FILE__)}"
