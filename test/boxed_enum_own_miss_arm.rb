# A boxed value's call of a name classes of the program answer too, an
# Enumerable's (find), where one of them takes another count of arguments:
# the miss's arms answer for the builtin kinds, and each answers boxed. A
# Range's blockless find, its Enumerator, went to them as the pointer
# beside the boxed arms, and the C did not compile.

class Rel
  def find(id)
    "rel #{id}"
  end
end

class Other
  def find(a, b)
    a + b
  end
end

def pick(n)
  case n
  when 0 then Rel.new
  when 1 then Other.new
  when 2 then (1..3)
  when 3 then ("a".."c")
  when 4 then [1, 2, 3]
  when 5 then { 1 => 2 }
  when 6 then [4, 5].each
  else "abc"
  end
end

8.times do |n|
  begin
    v = pick(n).find(4)
    if v.is_a?(Enumerator)
      puts "#{n}: Enumerator"
    else
      puts "#{n}: #{v.inspect}"
    end
  rescue ArgumentError => e
    puts "#{n}: #{e.class}: #{e.message}"
  rescue NoMethodError => e
    # (its message names each for a String here, a difference of its own)
    puts "#{n}: #{e.class}"
  end
end

# the Enumerator the arm answers walks the Range
e = pick(2).find(4)
puts e.next if e.is_a?(Enumerator)
