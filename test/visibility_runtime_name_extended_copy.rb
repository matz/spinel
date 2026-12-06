# A module method that sends a visibility it computed for a method named by
# a value (Rails' Module#redefine_method), extended into classes and called
# in their bodies, sets the visibility on the class it is called in: a call
# from outside then raises in CRuby's words, and a call from inside runs.
module Visibility
  def visibility_of(method)
    if private_method_defined?(method)
      :private
    elsif protected_method_defined?(method)
      :protected
    else
      :public
    end
  end
  def keep_visibility(method)
    visibility = visibility_of(method)
    send(visibility, method)
    method
  end
  def close(method)
    send(:private, method)
  end
end

class Box
  extend Visibility
  def hi = "hi"
  def run = "#{hi} from inside"
  keep_visibility :hi
end
class Crate
  extend Visibility
  def hi = "crate hi"
  close :hi
end

def attempt
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
attempt { Box.new.hi }
attempt { Box.new.run }
attempt { Crate.new.hi }
attempt { [Box.public_method_defined?(:hi), Crate.private_method_defined?(:hi)] }
