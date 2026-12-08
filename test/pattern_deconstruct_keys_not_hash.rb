# A #deconstruct_keys that answers no Hash is CRuby's TypeError when a
# hash pattern asks it, after it has run.
obj = Object.new
def obj.deconstruct_keys(*)
  ""
end
begin
  case obj
  in Object[a: 1]
    p :matched
  end
rescue TypeError => e
  puts e.message
end

class Pt
  def deconstruct_keys(keys)
    puts "asked #{keys.inspect}"
    5
  end
end
begin
  case Pt.new
  in {x:}
    p x
  end
rescue TypeError => e
  puts e.message
end
begin
  r = (Pt.new in {y: 1})
  p r
rescue TypeError => e
  puts e.message
end

class Good
  def deconstruct_keys(keys) = {x: 1}
end
case Good.new
in {x:}
  p x
end
