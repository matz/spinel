# spinel: gc-stress
# An instance of an Array or a Hash subclass is the Array or the Hash to a
# pattern, also where its class is known when the program is compiled: every
# array or hash pattern failed there, `in [first, *]` with NoMatchingPatternError.
class List < Array; end
class Numbers < Array
  def initialize(n) = super(Array.new(n) { |i| i * 10 })
end
class Opts < Hash; end
class Kid < List; end
class Own < Array
  def deconstruct = ["own", size]
end

list = List.new
list << "x" << "y"
case list
in [] then puts "empty"
in [only] then puts only
in [first, *rest] then puts "#{first} #{rest.inspect} #{rest.class}"
end
case list
in [String => a, "y" => b] if a == "x" then p a + b
end
case list
in List[a, b] then p [a, b]
end
case list
in Numbers[*] then puts "no"
in [Integer, *] then puts "no"
in [*, "y", *post] then p post
end
case list
in [_] | [_, _] => all then p all, all.class
end
p((list in [_, _, _]))
list => [_, last]
p last

case Numbers.new(3)
in [zero, *, n] then p zero + n
end
kid = Kid.new([1, [2, { k: 3 }]])
case kid
in [Integer => i, [j, { k: }]] then p i + j + k
end
case Own.new([1, 2])
in [name, n] then p name, n
end

opts = Opts.new
opts[:name] = "n"
opts[:size] = 2
case opts
in { name: Integer } then puts "no"
in { name: String => name, **more } then p name, more.keys
end
case opts
in Opts[size:] then p size
end
case opts
in { name:, size:, **nil } then p [name, size]
end
p((opts in { missing: }))
p((opts in [_, _]))
p((list in { name: }))
v = case list
    in [f, *] then f
    end
p v
def first_of(l)
  case l
  in [f, *] then f
  in [] then nil
  end
end
p first_of(List.new), first_of(list)
begin
  case Numbers.new(2)
  in [_] then p 1
  end
rescue NoMatchingPatternError => e
  puts "#{e.class}: #{e.message}"
end
