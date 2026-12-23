# dup and clone of a plain Time run the copy hooks of the program
def shown
  p yield
rescue NoMethodError => e
  puts e.message
end

def both = [Time.at(7).dup.to_i, Time.at(7).clone.to_i]

class Time
  def initialize_dup(other) = super
  def initialize_clone(other, freeze: nil) = super
end
shown { both }
shown { Time.at(7).clone(freeze: true).frozen? }

class Time
  remove_method :initialize_dup, :initialize_clone
  def initialize_dup(other)
    puts "dup of #{other.to_i}"
    super
  end

  def initialize_clone(other, freeze: nil)
    puts "clone of #{other.to_i}, freeze: #{freeze.inspect}"
    super
  end
end
shown { both }
shown { Time.at(7).clone(freeze: false).frozen? }

class Time
  remove_method :initialize_dup, :initialize_clone
  undef_method :initialize_dup
end
shown { Time.at(7).dup.to_i }
shown { Time.at(7).clone.to_i }

class Time
  undef_method :initialize_copy
end
shown { Time.at(7).clone.to_i }

class Time
  def initialize_clone(other, freeze: nil) = super
end
shown { Time.at(7).clone.to_i }

class Time
  remove_method :initialize_clone
  undef_method :initialize_clone
end
shown { Time.at(7).clone.to_i }
