# Qualify the original object before deconstructing it. A successful
# match binds from the answer already obtained by the condition.
class Qualifier
  def self.===(x)
    puts "test"
    $ok
  end
end
class Subject
  def deconstruct = (puts "array"; [7])
  def deconstruct_keys(keys) = (puts "hash"; {a: 2})
end
class Bad
  def deconstruct = 1
  def deconstruct_keys(keys) = 1
end

[Subject.new, Bad.new, 0].each do |v|
  [false, true].each do |ok|
    $ok = ok
    begin
      p(case v; in Qualifier[x] then x; else :miss; end)
    rescue TypeError => e
      puts e.message
    end
    begin
      p(case v; in Qualifier(a:) then a; else :miss; end)
    rescue TypeError => e
      puts e.message
    end
  end
end
