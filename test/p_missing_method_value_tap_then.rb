# p's value of an argument that raises before it has a value, read by
# tap and then: the NoMethodError or NameError is raised, as in CRuby.
begin
  (p (1..3).each_index).tap { }
rescue NoMethodError => e
  p e.class
end

begin
  (p (1..3).foo).tap { }
rescue NoMethodError => e
  p e.class
end

begin
  (p nil.foo).tap { }
rescue NoMethodError => e
  p e.class
end

begin
  (p (1..3).each_index).then { |v| p v }
rescue NoMethodError => e
  p e.class
end

begin
  (Missing::Y).then { |v| v }
rescue NameError => e
  p e.class
end

p((p 4).then { |v| v + 1 })
