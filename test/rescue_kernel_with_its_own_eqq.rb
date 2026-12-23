# A rescue clause calls Kernel.===, so one the program gives that answers
# false or nil lets the exception go on to the next clause.
def Kernel.===(e) = false

def run(n)
  begin
    raise "x"
  rescue Kernel
    puts "#{n} kernel"
  end
rescue RuntimeError
  puts "#{n} later"
end

run(1)

class << Kernel
  def ===(e) = nil
end
run(2)

Kernel.define_singleton_method(:===) { |e| false }
run(3)
