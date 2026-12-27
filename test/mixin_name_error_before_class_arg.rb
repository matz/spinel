# A mixin statement looks every argument up before it checks their kinds:
# a constant defined nowhere raises NameError ahead of a class's TypeError.
class Early
  begin
    include String, Loud
  rescue NameError
    puts "NameError"
  end
end
class Late
  begin
    include Loud2, String
  rescue NameError => e
    puts e.class
  end
  begin
    include String, Comparable
  rescue TypeError => e
    puts e.message
  end
end
