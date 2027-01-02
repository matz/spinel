# A lambda a method with a rescue or an ensure answers, passed on with `&`:
# its parameter takes the element it is given, whatever its type.
def guarded
  ->(x) { p x }
rescue
  nil
end
["a"].each(&guarded)
[1.5].each(&guarded)
[:s, nil].each(&guarded)

def ensured(k)
  ->(x) { p x }
ensure
  puts "done"
end
["a"].each(&ensured(1))

def failing
  raise "q"
rescue
  ->(x) { p x }
end
["r"].each(&failing)

class K
  def held
    l = ->(x) { p x }
    l
  rescue
    nil
  end

  def self.made
    ->(x) { p x }
  ensure
    1
  end
end
["a"].each(&K.new.held)
["b"].each(&K.made)
{"k" => "v"}.each(&K.new.held)

def sizes
  ->(x) { x.size }
rescue
  nil
end
p ["ab", "c"].map(&sizes), ["ab"].sum(&sizes), ["abc", "d"].sort_by(&sizes)

def succ
  ->(x) { x + 1 }
rescue
  nil
end
p [1, 2].map(&succ), [1.5].map(&succ)
