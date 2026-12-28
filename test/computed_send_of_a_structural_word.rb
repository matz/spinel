# spinel: not-cruby -- CRuby mixes the module in and makes the reader; a class's ancestors and methods are fixed at
# compile time, and a send of one of those words by a name the run gives raises NotImplementedError naming it, not
# NoMethodError for a method the class has.
module Extra
  def extra = 1
end
class Plain; end
class Own
  def self.add(x) = "own #{x}"
end

words = [:include, :prepend, :attr_accessor, :define_method, :add]
i = ARGV.size
[0, 1].each do |k|
  n = words[i + k]
  begin
    Integer.send(n, Extra)
  rescue NotImplementedError => e
    puts e.message
  end
end
begin
  Plain.public_send(words[i + 2], :z)
rescue NotImplementedError => e
  puts e.message
end
begin
  Plain.__send__(words[i + 3], :y) { 3 }
rescue NotImplementedError => e
  puts e.message
end
# the program's own class method of a name the run gives is unchanged, and so is a literal send
p Own.send(words[i + 4], 5)
Plain.send(:include, Extra)
p Plain.new.extra
# an object with no such method raises as before
begin
  [1].send(words[i], Extra)
rescue NoMethodError => e
  puts e.class
end

# a `method(n).call` keeps its NameError
begin
  Integer.method(words[i]).call(Extra)
rescue NameError => e
  puts e.class
end

# an object that has no `extend` keeps its NoMethodError
class Blank < BasicObject; end
begin
  Blank.new.__send__([:extend, :add][i], Extra)
rescue NoMethodError => e
  puts e.class
end
