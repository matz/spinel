# A refine whose target is a constant holding no Class or Module raises
# CRuby's TypeError where it runs; the lines before it run.
X = 1
S = "s"
puts "before"
module M
  puts "in M"
  begin
    refine X do
      def nope = 1
    end
  rescue TypeError => e
    puts e.message
  end
end
module N
  begin
    refine S do
    end
  rescue TypeError => e
    puts e.message
  end
end
p X
puts "after"
