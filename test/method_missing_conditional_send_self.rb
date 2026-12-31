# A method_missing defined under an `if` that sends to an object of its own
# class, beside a class that defines one twice under one `if`. (The compiler
# crashed.)
class Door
  if ARGV.empty?
    def method_missing(name, *args) = name == :stop ? :done : Door.new.__send__(:stop)
  end
end

p Door.new.lent(1)

class Gate
  if ARGV.empty?
    def method_missing(name, *args) = Door.new.__send__(name, *args)
    def method_missing(name, *args) = [:gate, name]
  end
end

p Gate.new.open

class Wall
  if ARGV.empty?
    def method_missing(name, *args) = args.empty? ? super : Wall.new.__send__(name)
  end
end

begin
  Wall.new.lent(1)
rescue NoMethodError => e
  p e.name
end
