# A bare call no method answers raises where it runs, so a begin whose body
# ends in it takes its value from its rescue alone, as it does for `raise`:
# a String, an exception, a name.
def in_method = (begin; missing_in_method; rescue NameError; "rescued"; end)
puts in_method
puts((begin; nothing_here; rescue NameError; "NameError"; end))
e = begin; nothing_there(1); rescue NoMethodError => x; x; end
p [e.class, e.name, e.args, e.receiver]
n = begin; gone; rescue NameError => x; x; end
p [n.class, n.name, n.receiver]
v = begin; gone_again; rescue NameError => x; x.name; end
p v
class K
  def go = (begin; absent; rescue NameError => e; e.message; end)
  def run = (begin; absent_call(1, 2); rescue NoMethodError => e; [e.name, e.args]; end)
end
p K.new.go
p K.new.run
w = case ARGV.size
    when 0 then begin; not_defined_anywhere; rescue NameError; :case_rescued; end
    else :other
    end
p w
# its else never runs, so the else gives the begin no value either
x = begin; nothing_here; rescue NameError; 4; else; "else"; end
p x
def em
  y = begin
    nothing_here
  rescue NameError
    [1]
  else
    "e"
  end
  y
end
p em
class B
  def initialize
    @b = begin; nothing_here; rescue NameError; 7; end
  end
  def b = @b
end
p B.new.b
