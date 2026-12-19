# A method with an anonymous rest called with too few arguments on a
# receiver of no known class: the count is not checked before the body of
# such a method runs, so its attr_reader of a parameter's name stays refused
# (Ruby raises ArgumentError).
class Obj
  def self.col(name, *)
    attr_reader(name)
    puts "col ran"
  end
end

k = [Obj, 1][ARGV.size]
begin
  k.col
  puts "returned"
rescue ArgumentError
  puts $!.message
end
