# A module the program nests under a standard library's name (T::Date) is
# not what a bare Date reads outside its lexical scope and ancestors.

module T
  module Date
  end

  module JSON
  end

  module All
    def self.included(base) = base.class_eval { include T::Date }
  end

  def self.date = Date
end

class Hooked
  include T::All
end

class Including
  include T

  def date = Date
end

def top = defined?(Date)

p top
p defined?(Date), defined?(JSON)
begin
  Date
rescue NameError => e
  puts e.message
end
begin
  Date.today
rescue NameError => e
  puts e.message
end
p Including.new.date
p T.date
p Hooked.include?(T::Date), Object.include?(T::Date)
