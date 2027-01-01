def install
  Rational.class_eval do
    def parts = [numerator, denominator]
  end
  Regexp.class_eval do
    def pattern = source
  end
  Proc.class_eval do
    def twice = [call, call]
    def label = :proc
  end
end

def install_a
  Regexp.class_eval do
    def kind = :a
  end
end

def install_b
  Regexp.class_eval do
    def kind = :b
  end
end

def install_first
  Rational.class_eval do
    def tag = :first
  end
end

def install_second
  Rational.class_eval do
    def tag = :second
  end
end

def install_opt_builtin
  Regexp.class_eval do
    def source(x = 1) = x
  end
end

def check
  p [(1r).respond_to?(:parts), /ab/.respond_to?(:pattern), proc {}.respond_to?(:twice)]
  p (2/3r).parts, /ab/.pattern, proc { 1 }.twice
rescue NoMethodError => e
  p e.name
end

p /x/.source
install_opt_builtin if ARGV.length > 99
check
p install
check

p /x/.respond_to?(:kind)
p install_a
p [/x/.respond_to?(:kind), /x/.kind]
p install_b
p /x/.kind
p install_a
p /x/.kind

p (1r).respond_to?(:tag)
p install_second
p [(1r).respond_to?(:tag), (1r).tag]
p install_first
p (1r).tag

# Object's and Kernel's methods answer until the class_eval runs
class Object
  def shade = :object
end
module Kernel
  def tone = :kernel
end
def install_shade
  Regexp.class_eval do
    def shade = :regexp
  end
  Proc.class_eval do
    def tone = :proc
  end
end
install_shade if ARGV.length > 99
p /x/.shade, proc {}.tone

# an ordinary reopening between two installs takes the name, and the next install takes it back
def install_x
  Rational.class_eval do
    def turn = :x
  end
end

def install_y
  Rational.class_eval do
    def turn = :y
  end
end

def show_turn = p((1r).turn)

install_x
show_turn
install_y
show_turn
class Rational
  def turn = :reopened
end
show_turn
install_x
show_turn
p (1r).respond_to?(:turn)
install_y
show_turn
