# A bare `method(:puts)` is Kernel's where the class's own def is under a condition that is false

class Maybe
  if ARGV.size > 3
    def puts(x) = Kernel.puts("M#{x}")
  end
  def capture = method(:puts)
end
Maybe.new.capture.call(10)
