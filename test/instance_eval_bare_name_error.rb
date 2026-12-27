# A bare name that nothing answers, in an instance_eval or instance_exec
# block on a builtin's value, is a NameError as anywhere else. It raised
# NoMethodError, as a call with parentheses or a receiver does.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue NameError => e
  puts "#{name}: #{e.class}: #{e.message} (#{e.name.inspect})"
end
try("Array") { [1].instance_eval { nosuch } }
try("String") { "a".instance_eval { nosuch } }
try("Integer") { 1.instance_eval { nosuch } }
try("Float") { 1.5.instance_eval { nosuch } }
try("Symbol") { :a.instance_eval { nosuch } }
try("Hash") { {a: 1}.instance_eval { nosuch } }
try("Range") { (1..2).instance_eval { nosuch } }
try("Enumerator") { [1].each.instance_eval { nosuch } }
try("nil") { nil.instance_eval { nosuch } }
try("instance_exec") { [1].instance_exec(2) { |x| nosuch } }
try("receiver") { [1].instance_eval { nosuch.size } }
try("argument of a call") { [1].instance_eval { push(nosuch) } }
try("interpolated") { [1].instance_eval { "<#{nosuch}>" } }
try("assigned") { [1].instance_eval { y = nosuch; y } }
try("index") { [1].instance_eval { self[nosuch] } }

# written as a call
try("parentheses") { [1].instance_eval { nosuch() } }
try("argument") { [1].instance_eval { nosuch 1 } }
try("self") { [1].instance_eval { self.nosuch } }
try("block") { [1].instance_eval { nosuch { } } }

# names that are there
try("method") { [1, 2].instance_eval { size } }
try("local") { x = 5; [1].instance_eval { x } }

# a rescue of NoMethodError lets it pass
begin
  begin
    [1].instance_eval { nosuch }
  rescue NoMethodError
    puts "NoMethodError"
  end
rescue NameError => e
  puts e.class, e.receiver.inspect
end

# as an operand
begin
  a = [1, 2]
  p a.instance_eval { size + nosuch }
rescue NameError => e
  puts e.message
end
