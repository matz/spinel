# const_get and its kin with a name that no constant can have.
module A; B = 1; module C; D = 2; end; end
def t
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message} #{e.name.to_s} #{e.receiver.inspect}"
rescue => e
  puts "#{e.class}: #{e.message}"
end
["Warehouse-thing", "a", "A::B-c", "A::b", "Foo bar", "A b::C", "", "A::", "::", "A::B", "::A::C::D", "X?", "A::B::C", "1A", "_A", "@A"].each do |name|
  t { Object.const_get(name) }
  t { Object.const_defined?(name) }
  t { Object.const_source_location(name)&.last }
end
t { A.const_get("X-y") }
t { A.const_get(:"X-y") }
t { A.const_get("C::D", false) }
t { A.const_get(:"C::D") }
t { A.const_defined?(:"C::D") }
t { A.const_defined?("C::E") }
t { A.const_defined?("String") }
t { A.const_defined?("String", false) }
t { A.const_defined?("C::String") }
t { A.const_set("X-y", 1) }
t { A.const_set("x", 1) }
