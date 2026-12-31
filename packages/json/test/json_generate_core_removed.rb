# JSON.generate(x) once the program has removed it.
require "json"
puts JSON.generate([1])
class << JSON; remove_method :generate; end
begin
  puts JSON.generate([2])
rescue NoMethodError => e
  puts e.message
end
