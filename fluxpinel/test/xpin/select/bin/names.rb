# The names of a compiled program that the interpreter uses: constants
# that are not classes, and methods of the top level. spinel keeps the
# first ones in C variables and the second ones in C functions, and no
# table names them. With `xpin compile --select`, the program gives each
# constant to the interpreter, and the interpreter defines the methods
# from this file.
require_relative "../lib/limits"

TOTALS = [:start, 0]
RATE = 1.5
UNSEEN = 1 if ARGV

def note(v) = TOTALS << v

def scaled(n, by = RATE)
  n * by
end

# A method that names a global variable: the interpreter has another copy
# of the variable, so it does not define the method.
$calls = 0
def calls = $calls += 1

p load(File.join(__dir__, "../plugins/names.rb"))
p TOTALS
p calls

# Two defs of one name. The second one is the method of the program, and
# it names a global variable: the interpreter keeps no copy of the first.
def again = 1
def again = $calls

# `$/` is a variable of the program too: the interpreter answers its
# default value, and not the value that the program gave it.
def separator = $/
