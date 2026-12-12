# A class of the program's own that shares a core class's name
# (N::Time < Base) is followed up its own superclasses, so a define_method
# in Base's singleton method still leaves N::Time's method_defined? guard
# to the run, as it does for any subclass of Base.

class Base
  def self.reg
    define_method(:quux) { "dynamic" }
  end
end

module N
  class Time < Base; end
  Time.reg
  class Time
    unless method_defined?(:quux)
      def tag = "static"
    end
  end
end

p N::Time.new.respond_to?(:tag)
p N::Time.new.quux
p ::Time.at(0).utc.year
