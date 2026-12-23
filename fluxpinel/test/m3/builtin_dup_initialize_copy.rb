def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
class A1 < Array; def initialize_copy(o); super; push(:x); end; end
class A2 < Array; def initialize_copy(o); $log << :a2; super; end; end
class H1 < Hash; def initialize_copy(o); super; self[:x] = 1; end; end
class S1 < String; def initialize_copy(o); super; self << "!"; end; end
$log = []
t { A1.new([1]).dup }
t { A1.new([1]).clone }
t { A2.new([1]).dup.to_a; $log }
t { H1.new.merge!(a: 1).dup.to_a }
t { S1.new("ab").dup }
t { S1.new("ab").clone.to_s }
t { A1.new([1]).dup.class }
class Array; def initialize_copy(o); $log << :arr; super; end; end
$log = []
t { [1, 2].dup; $log }
class A3 < Array; def initialize_dup(o); $log << [:dup, o.size]; super; end; def initialize_clone(o); $log << [:clone, o.size]; super; end; end
$log = []
t { A3.new([1, 2]).dup.size; A3.new([1, 2]).clone.size; $log }
