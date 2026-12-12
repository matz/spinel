# A `when` of a value class on a Class subject that is no local can never
# match: its arm is dropped, so a call in it no class answers is not refused.
case 1.class.class
when Array then p 1.class.class.size
else p :no
end

def k
  puts "k"
  1.class.class
end
r = case k
    when Array then k.size
    end
p r
r = case k
    when Array, Hash then k.size
    else :e
    end
p r
case [1].class
when Class then p :c
when String then p 1.class.class.size
else p :no
end
