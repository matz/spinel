# A superclass path through a module opened under a condition: the
# module exists in its own body, so a missing leaf raises NameError.
if ARGV.empty?
  module Search
    class Base; end
    class Ok < Search::Base
      puts "ok body"
    end
    p Search::Ok.superclass
    begin
      class Bypass < Search::Missing
        puts "body"
      end
    rescue NameError => e
      puts e.message
    end
    p Search.name
  end
end
puts "ok"
