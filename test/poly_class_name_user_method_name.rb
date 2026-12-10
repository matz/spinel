# A class method of the program named `name` types a class value's `name`
# poly; the builtin reader's String, or its nil, is boxed for that slot.
class Team
  def self.name
    [1, "team"][ARGV.size + 1]
  end
end

def note(label)
  puts "noted: " + label
end

p Team.name
p ArgumentError.new("x").class.name.to_s
begin
  raise KeyError, "k"
rescue Exception => e
  note(e.class.name.to_s)
end
p [1, "s"].first.class.name
p Class.new.name
p 3.class.to_s + "!"
# Module#name answers a frozen String, boxed or not
p ArgumentError.new("x").class.name.frozen?
p ArgumentError.new("x").class.to_s.frozen?
