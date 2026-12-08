# A native program. It starts at App.main, and the interpreter in the
# binary evaluates each argument as Ruby.
require "fluxpinel"

module App
  #: (Array[String]) -> nil
  def self.main(args)
    puts "native main: #{args.size}"
    args.each do |src|
      puts "#{src} => #{Fluxpinel.eval(src).inspect}"
    end
    nil
  end

  #: (Integer) -> Integer
  def self.twice(n)
    n * 2
  end
end
