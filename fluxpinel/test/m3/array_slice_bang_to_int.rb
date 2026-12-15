# Array#slice! takes an object with to_int as its index: the conversion runs
# after the frozen check, and a to_int of another kind or an object with none
# raises TypeError.

class I; def to_int = 1; end
class B; def to_int = "x"; end
class N; end
class L; def to_int = (puts "to_int"; 1); end
def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
t { [1, 2, 3].slice!(I.new) }
t { [1, 2, 3].freeze.slice!(I.new) }
t { [1, 2, 3].slice!(B.new) }
t { [1, 2, 3].slice!(N.new) }
t { [1, 2, 3].freeze.slice!(L.new) }
t { [1, 2, 3].slice!(L.new) }
t { [1.5, 2.5, 3.5].slice!(I.new) }
t { %w[a b c].slice!(I.new) }
t { [1, "a", :c].slice!(I.new) }
t { a = [1, "a", :c]; [a.slice!(I.new), a] }
t { a = %w[a b c]; [a.slice!(I.new), a] }
t { a = [1.5, 2.5, 3.5]; [a.slice!(I.new), a] }
t { a = [1, 2, 3]; [a.slice!(I.new), a] }
t { [1, 2, 3].slice!(I.new, I.new) }
t { [1, 2, 3].slice!(1.9) }
t { [1, 2, 3].slice!(nil) }
t { [1, 2, 3].slice!("a") }
t { [1,2,3].freeze.slice!(N.new) }
t { [1,2,3].freeze.slice!(nil) }
