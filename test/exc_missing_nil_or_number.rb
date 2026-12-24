# a method_missing of an exception class that gives a number or nil
class ArgumentError; def method_missing(n, *a) = n == :zork ? 5 : nil; end
class Fe < IndexError; def method_missing(n, *a) = n == :zork ? 2.5 : nil; end
class Fg < IndexError; end
[KeyError, ArgumentError, UncaughtThrowError, Fe, Fg].each do |c|
  begin
    c == UncaughtThrowError ? throw(:x) : raise(c, "m")
  rescue => e
    p((e.zed rescue :no))
    p((e.zork rescue :no))
    p((e.result rescue :no))
    x = (e.zork + 1 rescue 0)
    puts "#{x} #{e.zed rescue 1}"
  end
end
def ask(e) = e.zed
p ask(ArgumentError.new("a")), ask(Fe.new("a")), (ask(Fg.new("a")) rescue $!.message)
