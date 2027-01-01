# JSON.generate(x) once a method the program runs has made it private.
require "json"
module Guard
  def self.on
    class << JSON
      private :generate
    end
  end
end
puts JSON.generate([1])
Guard.on
begin
  puts JSON.generate([2])
rescue NoMethodError => e
  puts e.message
end
