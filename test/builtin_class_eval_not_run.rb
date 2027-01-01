# the program asks for a name by method_defined? and defined? ahead of the class_eval
def install_asked
  Regexp.class_eval do
    def asked = 1
  end
end
install_asked if ARGV.length > 99
p Regexp.method_defined?(:asked), Regexp.public_method_defined?(:asked), defined?(/x/.asked)
p((/x/.method(ARGV.empty? ? :asked : :source).arity rescue $!.class))

# another name of a class_eval beside it
def install_other
  Regexp.class_eval do
    def other = 1
  end
end
install_other if ARGV.length > 99
p((/x/.other rescue :none), defined?(/x/.asked))

# a name the class or Object has already, in a class_eval that does not run
def install_own
  Regexp.class_eval do
    def to_s = "redefined"
    def inspect = "redefined"
    def <=>(other) = 9
  end
  Rational.class_eval do
    def to_f = "redefined"
    def class = "redefined"
  end
end
install_own if ARGV.length > 99
p /ab/i, /ab/i.to_s, /ab/ <=> /ab/, 3r.to_f, 3r.class
