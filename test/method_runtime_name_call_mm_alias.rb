# A capture by a name that aliases method_missing is a real method, so it
# calls the body rather than raising NameError; a name no method answers still
# raises.
class Echo
  def method_missing(name, *args)
    "echo #{name} #{args.inspect}"
  end
  alias relay method_missing
end
name = ARGV.size > 5 ? :zz : :relay
p Echo.new.method(name).call(:hi, 2)
begin
  Echo.new.method(:nope).call(1)
rescue NameError => e
  p e.class
end
