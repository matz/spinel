# spinel: share
# nil in a variable of a class below a core class is compared as nil until the
# program gives Object an `==`, and by that one from then on, also where the
# class gets an `==` of its own later.

class Row < Struct.new(:v); end
class Fault < StandardError; end
class List < Array; end

class Holder
  def initialize(made)
    @row = nil
    @fault = nil
    @list = nil
    @row = Row.new(1) if made
    @fault = Fault.new("a") if made
    @list = List.new([1]) if made
  end

  def compare(time)
    puts "Row #{time}: #{[@row == 2, @row == 3, @row != 2, @row == nil].inspect}"
    puts "Fault #{time}: #{[@fault == 2, @fault == 3, @fault != 2, @fault == nil].inspect}"
    puts "List #{time}: #{[@list == 2, @list == 3, @list != 2, @list == nil].inspect}"
  end
end
Holder.new(true).compare("made")
Holder.new(false).compare("nil")

class Object
  def ==(o) = o.equal?(2)
end
Holder.new(true).compare("made, Object's")
Holder.new(false).compare("nil, Object's")

class Row
  def ==(o) = o.equal?(3)
end
class Fault
  def ==(o) = o.equal?(3)
end
class List
  def ==(o) = o.equal?(3)
end
Holder.new(true).compare("made, its own")
